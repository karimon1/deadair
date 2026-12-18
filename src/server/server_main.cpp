// DEAD AIR - dedicated server executable (headless; no SDL/OpenGL dependency).
#include <atomic>
#include <chrono>
#include <csignal>
#include <cstdio>
#include <string>
#include <thread>

#include <deque>
#include <iostream>
#include <mutex>

#ifdef _WIN32
#include <io.h>
#define DA_ISATTY_STDIN() _isatty(_fileno(stdin))
#else
#include <unistd.h>
#define DA_ISATTY_STDIN() isatty(STDIN_FILENO)
#endif

#include "core/config.h"
#include "deadair/version.h"
#include "core/fs.h"
#include "core/log.h"
#include "server/server.h"

using namespace da;

namespace {
std::atomic<bool> g_quit{false};
void onSignal(int) { g_quit = true; }

// Console input is read on its own thread (portable; works on terminals, pipes and Windows
// consoles). Lines are handed to the main loop, which owns the server.
std::mutex g_lineMutex;
std::deque<std::string> g_lines;
void consoleReader() {
    std::string line;
    while (!g_quit && std::getline(std::cin, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        std::lock_guard<std::mutex> lock(g_lineMutex);
        if (g_lines.size() < 64) g_lines.push_back(line.substr(0, 200));
    }
}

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
#ifdef SIGPIPE
    signal(SIGPIPE, SIG_IGN);
#endif

    bool interactive = DA_ISATTY_STDIN() || cfg.getBool("console");
    if (interactive) std::thread(consoleReader).detach();
    auto last = std::chrono::steady_clock::now();
    double statusTimer = 0;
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
        std::deque<std::string> pending;
        {
            std::lock_guard<std::mutex> lock(g_lineMutex);
            pending.swap(g_lines);
        }
        for (const std::string& l : pending) handleConsole(server, l);
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    LOGI("shutting down");
    server.stop();
    return 0;
}
