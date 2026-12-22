#include "platform/Control.h"
#include "platform/MacDevices.h"
#include "platform/PlayOptions.h"
#include <csignal>
#include <iostream>
#include <thread>

namespace {
using namespace sq;
using namespace std::chrono_literals;
volatile std::sig_atomic_t stopping = 0;
void stop(int) { stopping = 1; }

struct ConsoleDevices : MacDevices {
    bool shutdownRequested() override { return stopping; }
};

void play(PlayOptions options) {
    ConsoleDevices devices;
    // Keep the name reserved until after the source is destroyed.
    Player* running = nullptr;
    Control control(service, [&](Command cmd, double requestedAt) {
        if (cmd == Command::quit) {
            stopping = 1;
            return true;
        }
        return !stopping && !options.seconds && running && running->arm(requestedAt);
    });
    PerformanceSource source(PerformanceSource::daw);
    Player player(devices, source, options);
    running = &player;
    // Keep the source alive even when panic or native release reports an error.
    struct Drain { ~Drain() { std::this_thread::sleep_for(50ms); } } drain;
    std::cout << "Select ATOM SQ Middleware only. " << (options.seconds
        ? "On Song, hold 1 + 6 for one second, then release. Any page button ends the test."
        : "Run sq-play --arm for each Song visit. Page buttons exit Song. sq-play --quit stops the helper.")
        << std::endl;
    while (!stopping && !player.finished() && std::cout) {
        bool active = player.active();
        try {
            player.poll();
        } catch (const std::exception& e) {
            if (options.seconds) throw;
            std::cerr << e.what() << "; visit ended. Check routing before rearming.\n";
        }
        if (active != player.active())
            std::cout << (active ? "Song ended" : "Song active") << std::endl;
        auto interval = player.active() ? 1ms : 10ms;
        if (CFRunLoopRunInMode(kCFRunLoopDefaultMode, interval.count() / 1000.0, false)
            == kCFRunLoopRunFinished) std::this_thread::sleep_for(interval);
    }
    player.stop();
}
}

int main(int argc, char** argv) try {
    std::vector<std::string_view> args(argv + 1, argv + argc);
    if (args.size() == 1 && (args[0] == "--arm" || args[0] == "--quit")) {
        bool arm = args[0] == "--arm";
        if (!Control::request(service, arm ? Command::arm : Command::quit))
            throw std::runtime_error(arm
                ? "Not armed. Check the ATM SQ connection and whether a visit is already in progress."
                : "Quit declined. If the menu bar app is running, choose Quit ATOM SQ Middleware there.");
        std::cout << (arm ? "Within 30 seconds on Song, hold 1 + 6 for one second, then release.\n"
                          : "Stopping ATOM SQ Middleware.\n");
        return 0;
    }
    auto options = playOptions(args);
    for (int sig : {SIGINT, SIGTERM, SIGHUP, SIGQUIT}) std::signal(sig, stop);
    std::signal(SIGPIPE, SIG_IGN);
    play(options);
    return 0;
} catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
}
