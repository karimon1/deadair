// SLOPARENA - server browser menu page: LAN broadcast discovery, favorites (internet servers
// queried directly), ping, player counts, join on select.
#include <algorithm>
#include <cstdio>

#include "client/game_app.h"
#include "core/log.h"

namespace da {

std::shared_ptr<MenuPage> GameApp::browserPage() {
    auto p = std::make_shared<MenuPage>();
    p->title = "SERVER BROWSER";
    p->pageNumber = "P330";
    p->subtitle = "SCANNING LAN (UDP BROADCAST) AND FAVORITES";
    p->footer = "AUTO-REFRESH 5S";
    if (!browser_.isOpen() && !browser_.open()) setStatus("BROWSER SOCKET FAILED");
    auto favorites = [this] {
        std::vector<std::string> out;
        std::string s = cfg_.getString("cl_favorites");
        size_t a = 0;
        while (a < s.size()) {
            size_t b = s.find(',', a);
            if (b == std::string::npos) b = s.size();
            std::string t = trim(s.substr(a, b - a));
            if (!t.empty()) out.push_back(t);
            a = b + 1;
        }
        return out;
    };
    browser_.refresh(favorites(), kDefaultPort, 4);
    p->refresh = [this, favorites](MenuPage& page) {
        browser_.update();
        if (browser_.sinceRefresh() > 5.0) browser_.refresh(favorites(), kDefaultPort, 4);
        int keepSel = page.selected;
        page.items.clear();
        MenuItem refresh;
        refresh.kind = MenuItemKind::Action;
        refresh.label = "REFRESH";
        refresh.action = [this, favorites] { browser_.refresh(favorites(), kDefaultPort, 4); };
        page.items.push_back(refresh);
        MenuItem hdr;
        hdr.kind = MenuItemKind::Label;
        hdr.label = "SERVER                          ARENA        PLAYERS  PING";
        page.items.push_back(hdr);
        int shown = 0;
        std::vector<BrowserEntry> entries = browser_.entries();
        std::sort(entries.begin(), entries.end(), [](const BrowserEntry& a, const BrowserEntry& b) {
            if (a.responded != b.responded) return a.responded;
            return a.pingMs < b.pingMs;
        });
        for (const BrowserEntry& e : entries) {
            MenuItem it;
            it.kind = MenuItemKind::Action;
            char buf[160];
            if (e.responded) {
                bool compatible = e.info.protocol == kProtocolVersion;
                snprintf(buf, sizeof(buf), "%-30.30s  %-11.11s  %2d/%-2d%s  %4d", e.info.name.c_str(), e.info.map.c_str(),
                         (int)e.info.players, (int)e.info.maxPlayers, e.info.bots ? "*" : " ", e.pingMs);
                it.label = buf;
                it.help = e.address() + (compatible ? "" : "  (INCOMPATIBLE PROTOCOL)") + (e.info.bots ? "  * INCLUDES BOTS" : "");
                if (!compatible) it.color = {0.6f, 0.3f, 0.3f, 1};
                std::string addr = e.address();
                it.action = [this, addr] { joinAddress(addr); };
                ++shown;
            } else {
                if (!e.favorite) continue;
                snprintf(buf, sizeof(buf), "%-30.30s  (NO RESPONSE)", e.address().c_str());
                it.label = buf;
                it.color = {0.5f, 0.5f, 0.5f, 1};
                std::string addr = e.address();
                it.action = [this, addr] { joinAddress(addr); };
                it.help = "FAVORITE NOT RESPONDING. ENTER TO TRY ANYWAY";
            }
            page.items.push_back(it);
        }
        if (shown == 0) {
            MenuItem none;
            none.kind = MenuItemKind::Label;
            none.label = browser_.sinceRefresh() < 1.0 ? "SCANNING..." : "NO BROADCASTS FOUND. HOST ONE, OR JOIN BY ADDRESS.";
            page.items.push_back(none);
        }
        page.selected = std::min(keepSel, (int)page.items.size() - 1);
    };
    p->onBack = [this] {
        browser_.close();
        menu_.pop();
    };
    return p;
}

}  // namespace da
