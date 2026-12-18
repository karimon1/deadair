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
    if (editing_ || waitingBind_) return;
    moveSel(-1);
    if (sound.move) sound.move();
}
void Menu::keyDown() {
    if (editing_ || waitingBind_) return;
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
    if (editing_ || waitingBind_ || !top() || top()->items.empty()) return;
    adjust(top()->items[(size_t)top()->selected], -1);
}
void Menu::keyRight() {
    if (editing_ || waitingBind_ || !top() || top()->items.empty()) return;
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
    float px = 18 * s;
    float lh = 26 * s;

    // panel
    float pw = std::min(W - 64 * s, 920 * s);
    float x0 = (W - pw) / 2, y0 = std::max(30.0f * s, (H - std::min(H - 60 * s, 620 * s)) / 2);
    float contentHeight = (float)p->items.size() * lh + 145 * s;
    float ph = std::min(H - 60 * s, std::min(620 * s, std::max(260 * s, contentHeight)));
    y0 = (H - ph) * 0.5f;
    ui.rect(x0, y0, pw, ph, {0.78f, 0.80f, 0.82f, 1});
    ui.rectOutline(x0, y0, pw, ph, 2 * s, {0.92f, 0.94f, 0.96f, 1});
    ui.rect(x0 + 2 * s, y0 + 2 * s, pw - 4 * s, 30 * s, {0.05f, 0.20f, 0.48f, 1});
    const std::string windowTitle = p->title == "SLOPARENA" ? "MAIN MENU" : p->title;
    ui.text(x0 + 12 * s, y0 + 7 * s, "SLOPARENA  -  " + windowTitle, 15 * s, kWhite);
    ui.text(x0 + pw - 30 * s, y0 + 7 * s, "_  X", 15 * s, kWhite, TXT_RIGHT);
    float y = y0 + 46 * s;
    if (!p->subtitle.empty()) {
        ui.text(x0 + 22 * s, y, p->subtitle, 13 * s, {0.12f, 0.16f, 0.20f, 1});
        y += 25 * s;
    }

    // items (scrolling)
    float listTop = y, listBottom = y0 + ph - 64 * s;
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
            ui.text(x0 + 22 * s, y + 4 * s, label, 14 * s, it.color.w > 0 ? it.color : Vec4{0.25f, 0.29f, 0.33f, 1});
            y += lh * 0.8f;
            continue;
        }
        hits_.push_back({y, y + lh, i, valueX + 100 * s});
        if (sel) {
            ui.rect(x0 + 10 * s, y, pw - 20 * s, lh - 2 * s, {0.10f, 0.34f, 0.68f, 1.0f});
        }
        Vec4 c = sel ? kWhite : (it.color.w > 0 ? it.color : Vec4{0.08f, 0.11f, 0.14f, 1});
        ui.text(x0 + 22 * s, y + 3 * s, label, px, c);
        std::string val;
        if (waitingBind_ && sel) val = std::fmod(t, 0.8f) < 0.4f ? "PRESS A KEY..." : "               ";
        else if (editing_ && sel) val = editBuf_ + (std::fmod(t, 0.8f) < 0.4f ? "_" : " ");
        else val = valueText(it);
        if (!val.empty()) ui.text(valueX, y + 3 * s, val, px, sel ? kWhite : Vec4{0.12f, 0.19f, 0.26f, 1});
        y += lh;
    }
    if (p->scroll > 0) ui.text(x0 + pw - 40 * s, listTop - 2 * s, "^", px, kYellow);
    if (p->scroll + visible < (int)p->items.size()) ui.text(x0 + pw - 40 * s, listBottom - lh * 0.6f, "v", px, kYellow);

    // help line for selected item
    float fy = y0 + ph - 54 * s;
    if (!p->items.empty() && !p->items[(size_t)p->selected].help.empty())
        ui.text(x0 + 22 * s, fy, p->items[(size_t)p->selected].help, 13 * s, {0.12f, 0.18f, 0.22f, 1});
    if (!statusLine.empty() && statusAge < 8.0f)
        ui.text(x0 + 22 * s, fy + 17 * s, statusLine, 13 * s, {0.7f, 0.08f, 0.06f, 1});
    ui.rect(x0 + 2 * s, y0 + ph - 27 * s, pw - 4 * s, 25 * s, {0.68f, 0.71f, 0.73f, 1});
    std::string footer = p->footer.empty() ? "ENTER: SELECT      ARROWS: NAVIGATE      ESC: BACK" : p->footer;
    ui.text(x0 + 12 * s, y0 + ph - 22 * s, footer, 12 * s, {0.15f, 0.18f, 0.21f, 1});
}

}  // namespace da
