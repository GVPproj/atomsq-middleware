#include "platform/Control.h"
#include "platform/CoreMidi.h"
#include "platform/PlayOptions.h"
#include <spawn.h>
#include <stdexcept>
#include <sys/wait.h>
#include <unistd.h>

using namespace sq;
extern char **environ;

int main(int argc, char** argv) {
    auto persistent = playOptions({"--device","ATM SQ","--persistent"});
    auto timed = playOptions({"--device","ATM SQ","--seconds","180"});
    if (persistent.seconds || !persistent.preview || timed.seconds != 180 || timed.preview) return 7;
    if (!playOptions({"--device","ATM SQ","--seconds","300","--panel-preview"}).preview) return 8;
    for (auto bad : {"--seconds", "--background", "--panel-preview"}) {
        try {
            playOptions({"--device","ATM SQ",bad});
            return 9;
        } catch (const std::invalid_argument&) {}
    }
    // Separate bootstrap name: never talk to a running player or open MIDI.
    std::string name = argc == 2 ? argv[1] : "org.gvpproj.sq-test." + std::to_string(getpid());
    if (argc == 2) {
        try {
            Control duplicate(name, [](Command, double) { return false; });
            return 1;
        } catch (const std::runtime_error&) {}
        if (!Control::request(name, Command::arm)) return 2;
        if (Control::request(name, Command::arm)) return 3;
        return Control::request(name, Command::quit) ? 0 : 4;
    }

    bool armed = false, quit = false;
    double started = nowMs();
    Control owner(name, [&](Command cmd, double requestedAt) {
        if (requestedAt < started || requestedAt > nowMs()) return false;
        if (cmd == Command::quit) return quit = true;
        if (armed) return false;
        return armed = true;
    });
    pid_t child;
    char* args[]{argv[0], name.data(), nullptr};
    if (posix_spawn(&child, argv[0], nullptr, nullptr, args, environ)) return 5;
    int status = 0;
    while (!waitpid(child, &status, WNOHANG))
        CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.01, false);
    return armed && quit && WIFEXITED(status) && WEXITSTATUS(status) == 0 ? 0 : 6;
}
