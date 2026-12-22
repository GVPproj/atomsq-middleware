#include "Control.h"
#include "CoreMidi.h"
#include <stdexcept>

namespace sq {
struct PortName {
    CFStringRef key;
    explicit PortName(const std::string& name)
        : key(CFStringCreateWithCString(nullptr, name.c_str(), kCFStringEncodingUTF8)) {}
    ~PortName() { CFRelease(key); }
};

static CFDataRef respond(CFMessagePortRef, SInt32 id, CFDataRef data, void* context) {
    auto& handle = *static_cast<Control::Handler*>(context);
    UInt8 accepted = 0;
    auto cmd = static_cast<Command>(id);
    try {
        double requestedAt;
        if (data && CFDataGetLength(data) == sizeof(requestedAt) &&
            (cmd == Command::arm || cmd == Command::quit)) {
            CFDataGetBytes(data, CFRangeMake(0, sizeof(requestedAt)), reinterpret_cast<UInt8*>(&requestedAt));
            auto age = nowMs() - requestedAt;
            if (age >= 0 && age < 1000) accepted = handle(cmd, requestedAt);
        }
    } catch (...) {
        // Never unwind through the CF run loop.
    }
    return CFDataCreate(nullptr, &accepted, 1);
}

Control::Control(const std::string& name, Handler handler) : handle(std::move(handler)) {
    CFMessagePortContext context{0, &handle, nullptr, nullptr, nullptr};
    Boolean existing = false;
    port = CFMessagePortCreateLocal(nullptr, PortName(name).key, respond, &context, &existing);
    if (!port || existing) {
        if (port) CFRelease(port);
        throw std::runtime_error("Cannot register ATOM SQ Middleware. Is another helper running?");
    }
    auto source = CFMessagePortCreateRunLoopSource(nullptr, port, 0);
    CFRunLoopAddSource(CFRunLoopGetCurrent(), source, kCFRunLoopDefaultMode);
    CFRelease(source);
}

Control::~Control() {
    CFMessagePortInvalidate(port);
    CFRelease(port);
}

bool Control::request(const std::string& name, Command command) {
    auto remote = CFMessagePortCreateRemote(nullptr, PortName(name).key);
    if (!remote) throw std::runtime_error("ATOM SQ Middleware is not running");
    CFDataRef reply = nullptr;
    double sent = nowMs();
    auto data = CFDataCreate(nullptr, reinterpret_cast<const UInt8*>(&sent), sizeof(sent));
    auto result = CFMessagePortSendRequest(remote, static_cast<SInt32>(command), data,
                                           1, 2, kCFRunLoopDefaultMode, &reply);
    CFRelease(data);
    CFRelease(remote);
    bool accepted = reply && CFDataGetLength(reply) == 1 && *CFDataGetBytePtr(reply);
    if (reply) CFRelease(reply);
    if (result != kCFMessagePortSuccess) throw std::runtime_error("ATOM SQ Middleware did not respond");
    return accepted;
}
}
