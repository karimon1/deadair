// DEAD AIR - menu framework: stacked pages of items bound to config values ("cvars"),
// rendered as teletext / broadcast-test-card pages. Keyboard, mouse and text entry.
#pragma once

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "core/config.h"
#include "ui/ui_draw.h"

namespace da {

enum class MenuItemKind { Action, Toggle, Slider, Choice, Text, Bind, Label, Spacer };

struct MenuItem {
    MenuItemKind kind = MenuItemKind::Action;
    std::string label;
    std::string cvar;
    std::string help;
    // slider
    float minV = 0, maxV = 1, step = 0.1f;
    int decimals = 2;
    // choice: displayed labels and stored values
    std::vector<std::string> choices, values;
    // text
    size_t maxLen = 24;
    std::string allowed;  // empty = printable ASCII
    std::function<void()> action;
    std::function<void()> onChange;
    std::function<std::string()> dynamicLabel;
    std::function<std::string()> dynamicValue;
    Vec4 color{0, 0, 0, 0};  // optional override (w > 0)
};

struct MenuPage {
    std::string title;
    std::string subtitle;
    std::string pageNumber;  // teletext "P100"
    std::vector<MenuItem> items;
    std::function<void(MenuPage&)> refresh;  // rebuild dynamic content each frame
    std::function<void()> onBack;
    int selected = 0;
    int scroll = 0;
    std::string footer;
};

// Callbacks the menu needs from its owner.
struct MenuSound {
    std::function<void()> move, select, back;
};

class Menu {
public:
    explicit Menu(Config& cfg) : cfg_(cfg) {}
    void push(std::shared_ptr<MenuPage> p);
    void pop();
    void clear() { stack_.clear(); }
    bool empty() const { return stack_.empty(); }
    MenuPage* top() { return stack_.empty() ? nullptr : stack_.back().get(); }
    size_t depth() const { return stack_.size(); }

    // input; return true if consumed
    void keyUp();
    void keyDown();
    void keyLeft();
    void keyRight();
    void keyEnter();
    void keyBack();
    void keyBackspace();
    void textInput(const std::string& utf8);
    void mouseMove(float x, float y);
    void mouseClick(float x, float y, bool right);
    void wheel(int dy);
    bool editing() const { return editing_; }
    bool waitingForBind() const { return waitingBind_; }
    void captureBind(const std::string& value);

    void draw(UIDraw& ui, float time, bool overGame);
    MenuSound sound;
    std::string statusLine;  // shown at the bottom (errors, connecting...)
    float statusAge = 0;

private:
    bool selectable(const MenuItem& it) const;
    void moveSel(int dir);
    void adjust(MenuItem& it, int dir);
    std::string valueText(const MenuItem& it) const;
    void changed(MenuItem& it);
    Config& cfg_;
    std::vector<std::shared_ptr<MenuPage>> stack_;
    bool editing_ = false;
    bool waitingBind_ = false;
    std::string editBuf_;
    // layout cache for mouse hit tests
    struct Hit { float y0, y1; int index; float valueX; };
    std::vector<Hit> hits_;
    float listX0_ = 0, listX1_ = 0;
};

}  // namespace da
