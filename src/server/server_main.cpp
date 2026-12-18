// DEAD AIR - dedicated server executable (headless; no SDL/OpenGL dependency).
#include <atomic>
#include <chrono>
#include <csignal>
#include <cstdio>
#include <string>
#include <thread>

#include <poll.h>
#include <unistd.h>

#include "core/config.h"
#include "deadair/version.h"
#include "core/fs.h"
#include "core/log.h"
#include "server/server.h"

using namespace da;

namespace {
std::atomic<bool> g_quit{false};
void onSignal(int) { g_quit = true; }

void printHelp() {
    printf(
        "DEAD AIR dedicated server\n"
        "usage: deadair_server [--config=FILE] [+key value ...]\n"
        "  +sv_port N  +sv_name \"NAME\"  +sv_map NAME  +sv_maxplayers N  +sv_bots N\n"
        "  +sv_botskill 1-5  +sv_timelimit SEC  +sv_fraglimit N  +sv_snaprate HZ  +sv_autohop 0/1\n"
        "console commands: status, addbot [skill], removebot, kick <id>, restart, say <text>, quit\n");
}

void handleConsole(Server& sv, const std::string& line) {
    auto tok = splitWs(line);
    if (tok.empty()) return;
    const std::string& c = tok[0];
    if (c == "status") printf("%s", sv.statusText().c_str());
    else if (c == "quit" || c == "exit") g_quit = true;
    else if (c == "restart") sv.world()->restartMatch();
    else if (c == "addbot") sv.addBot(tok.size() > 1 ? atoi(tok[1].c_str()) : sv.config().botSkill);
    else if (c == "removebot") sv.removeBot();
    else if (c == "kick" && tok.size() > 1) sv.kick(atoi(tok[1].c_str()), "KICKED BY OPERATOR");
    else if (c == "help") printHelp();
    else printf("unknown command '%s' (try help)\n", c.c_str());
    fflush(stdout);
}
}  // namespace

int main(int argc, char** argv) {
    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        if (a == "-h" || a == "--help") {
            printHelp();
            return 0;
        }
    }
    logSetTag("SV");
    LOGI("DEAD AIR dedicated server %s", DEADAIR_VERSION_STRING);
    fsInit(argv[0]);
    Config cfg;
    std::string cfgFile = fsDataPath("config/server.cfg");
    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        if (a.rfind("--config=", 0) == 0) cfgFile = a.substr(9);
    }
    cfg.loadFile(cfgFile);
    cfg.applyArgs(argc, argv);
    if (cfg.getBool("log_debug")) logSetLevel(LogLevel::Debug);

    ServerConfig sc;
    sc.loadFrom(cfg);
    Server server;
    std::string err;
    if (!server.start(sc, err)) {
        LOGE("server failed to start: %s", err.c_str());
        return 1;
    }
    signal(SIGINT, onSignal);
    signal(SIGTERM, onSignal);
    signal(SIGPIPE, SIG_IGN);

    bool interactive = isatty(STDIN_FILENO) || cfg.getBool("console");
    auto last = std::chrono::steady_clock::now();
    double statusTimer = 0;
    std::string lineBuf;
    while (!g_quit) {
        auto now = std::chrono::steady_clock::now();
        double dt = std::chrono::duration<double>(now - last).count();
        last = now;
        server.update(dt);

        statusTimer += dt;
        if (statusTimer > 60.0) {
            statusTimer = 0;
            LOGI("%s", server.statusText().c_str());
        }
        if (interactive) {
            pollfd pfd{STDIN_FILENO, POLLIN, 0};
            if (poll(&pfd, 1, 0) > 0 && (pfd.revents & POLLIN)) {
                char buf[256];
                ssize_t n = read(STDIN_FILENO, buf, sizeof(buf));
                if (n <= 0) interactive = false;
                for (ssize_t i = 0; i < n; ++i) {
                    if (buf[i] == '\n') {
                        handleConsole(server, lineBuf);
                        lineBuf.clear();
                    } else if (lineBuf.size() < 200) {
                        lineBuf += buf[i];
                    }
                }
            }
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    LOGI("shutting down");
    server.stop();
    return 0;
}
