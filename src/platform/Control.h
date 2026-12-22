#pragma once
#include <CoreFoundation/CoreFoundation.h>
#include <functional>
#include <string>

namespace sq {
inline constexpr auto service = "org.gvpproj.sq-chords";
enum class Command : SInt32 { arm = 1, quit };

// Register before publishing the virtual source. Only the process owning
// this local name may start a player in this login session.
class Control {
public:
    using Handler = std::function<bool(Command, double requestedAt)>;
    Control(const std::string& name, Handler handler);
    ~Control();
    Control(const Control&) = delete;
    Control& operator=(const Control&) = delete;
    static bool request(const std::string& name, Command command);
private:
    Handler handle;
    CFMessagePortRef port;
};
}
