#include "platform/CoreMidi.h"
#include "Mockups.h"
#include <charconv>
#include <chrono>
#include <csignal>
#include <iomanip>
#include <iostream>
#include <optional>
#include <stdexcept>
#include <thread>

namespace {
using namespace sq;
using namespace std::chrono_literals;
volatile std::sig_atomic_t stopping = 0;
void stop(int) { stopping = 1; }

void list() {
    for (auto& port : endpoints())
        std::cout << (port.source ? "source " : "destination ") << port.id << " '"
                  << port.display << "' name='" << port.name << "' entity='" << port.entityName
                  << "' device='" << port.deviceName << "' manufacturer='" << port.manufacturer
                  << "' model='" << port.model << "' driver='" << port.driver
                  << "' offline=" << port.offline << '\n';
}

// Audio MIDI Setup can label a USB endpoint by an attached external device.
// Report only the association count, never other devices' names or IDs.
std::string externalLinks(MIDIObjectRef ref) {
    auto key = kMIDIPropertyConnectionUniqueID;
    SInt32 id = 0;
    auto status = MIDIObjectGetIntegerProperty(ref, key, &id);
    if (status == noErr) return id ? "1" : "0";
    if (status == kMIDIUnknownProperty) return "0";
    CFDataRef ids = nullptr;
    if (MIDIObjectGetDataProperty(ref, key, &ids) || !ids) return "?";
    auto size = CFDataGetLength(ids);
    CFRelease(ids);
    return size % sizeof(SInt32) ? "?" : std::to_string(size / sizeof(SInt32));
}

// Query metadata only. Missing properties are not equivalent to zero.
void routes() {
    auto ports = endpoints();
    auto main = selectSQ(ports, "ATM SQ");
    auto device = main.dest.device;
    auto show = [](MIDIObjectRef obj, CFStringRef key, const char* label) {
        SInt32 value = 0;
        std::cout << " " << label << "=";
        if (MIDIObjectGetIntegerProperty(obj, key, &value) == noErr) std::cout << value;
        else std::cout << "?";
    };
    std::cout << "ATM SQ " << main.dest.driver;
    show(device, kMIDIPropertyMaxSysExSpeed, "max-sysex-Bps");
    std::cout << '\n';
    for (ItemCount i = 0; i < MIDIDeviceGetNumberOfEntities(device); ++i) {
        auto entity = MIDIDeviceGetEntity(device, i);
        if (!entity) continue;
        std::cout << "entity " << i << (entity == main.dest.entity ? " [diagnostic target]" : "")
                  << " sources=" << MIDIEntityGetNumberOfSources(entity)
                  << " destinations=" << MIDIEntityGetNumberOfDestinations(entity) << '\n';
        for (auto& p : ports) {
            if (p.device != device || p.entity != entity) continue;
            std::cout << (p.source ? "  source " : "  destination ") << p.display
                      << " offline=" << p.offline << " external-links=" << externalLinks(p.ref);
            show(p.ref, kMIDIPropertyProtocolID, "protocol");
            show(p.ref, p.source ? kMIDIPropertyTransmitChannels : kMIDIPropertyReceiveChannels,
                 "channel-mask");
            if (!p.source) {
                show(p.ref, kMIDIPropertyMaxSysExSpeed, "max-sysex-Bps");
                show(p.ref, kMIDIPropertyAdvanceScheduleTimeMuSec, "schedule-us");
            }
            std::cout << '\n';
        }
    }
}

void log(double time, const char* direction, const Message& bytes) {
    std::cout << std::fixed << std::setprecision(3) << time << " ms " << direction;
    for (auto b : bytes)
        std::cout << ' ' << std::hex << std::uppercase << std::setfill('0') << std::setw(2) << int(b);
    std::cout << std::dec;
    if (bytes.size() == 3 && (bytes[0] >> 4) == 14) {
        int position = bytes[1] + 128 * bytes[2];
        std::cout << "  bend=" << position << " strip?=" << position * 25 / 16384 + 1 << "/25";
    } else if (bytes.size() == 3 && (bytes[0] >> 4) == 11 && bytes[1] == 64) {
        std::cout << "  CC64=" << int(bytes[2]) << " (touch/sustain?)";
    }
    std::cout << std::endl;
}

struct Logged : MidiTransport {
    explicit Logged(CoreMidi* midi) : midi(midi) {}
    CoreMidi* midi;
    const double start = nowMs();
    void send(const Message& m) override {
        auto time = nowMs();
        if (midi) midi->send(m);
        log(time - start, midi ? "TX" : "SIM", m);
    }
};

void stage(Panel& panel, std::string_view command) {
    if (command == "pad") panel.setPadColor(0, {127,0,0});
    else if (command == "lcd" || command == "lcd-live")
        panel.setDisplayField(6, "ATOM SQ MIDDLEWARE", {0,96,80});
    else if (command == "fields") {
        for (int i = 0; i < 14; ++i) panel.setDisplayField(i, std::to_string(i), {90,90,90});
    } else if (command == "mock-chord" || command == "mock-harp") {
        mockup(panel, command == "mock-harp");
    } else if (command != "native") throw std::invalid_argument("Unknown diagnostic");
}

// Independent of native mode. Only Timing Clock, never transport commands.
// At 24 pulses/beat, 25 ms per pulse is 100 BPM. Don't catch up in bursts.
void clockCheck(Logged& out, int seconds) {
    const Message pulse{0xf8};
    using Clock = std::chrono::steady_clock;
    auto next = Clock::now();
    const auto deadline = next + std::chrono::seconds(seconds);
    while (!stopping && std::cout && Clock::now() < deadline) {
        out.send(pulse);
        next += 25ms;
        if (next < Clock::now() + 20ms) next = Clock::now() + 25ms;
        if (next >= deadline) break;
        std::this_thread::sleep_until(next);
    }
}

int run(int argc, char** argv) {
    const char* usage = "sq-diag list | routes | {monitor|identify|clock|native|release|pad|lcd|lcd-live|fields|mock-chord|mock-harp}"
                        " {--device 'ATM SQ'|--dry-run} [--seconds 1..300] [--packet-list (lcd only)]";
    if (argc == 2 && std::string_view(argv[1]) == "list") { list(); return 0; }
    if (argc == 2 && std::string_view(argv[1]) == "routes") { routes(); return 0; }
    if (argc < 3) throw std::invalid_argument(usage);
    std::string_view command(argv[1]);
    auto path = SendPath::eventList;
    if (command == "lcd" && std::string_view(argv[argc - 1]) == "--packet-list") {
        path = SendPath::packetList;
        --argc;
    }
    bool dry = std::string_view(argv[2]) == "--dry-run";
    int next = dry ? 3 : 4;
    if ((!dry && std::string_view(argv[2]) != "--device") ||
        (argc != next && argc != next + 2) || (dry && command == "monitor"))
        throw std::invalid_argument(usage);
    bool clockOnly = command == "clock";
    bool native = !clockOnly && command != "monitor" && command != "identify" && command != "release";
    Panel panel;
    if (native) stage(panel, command);
    int seconds = command == "identify" ? 2 : 15;
    if (clockOnly) seconds = 8;
    if (dry) seconds = 1;
    if (argc == next + 2) {
        std::string_view value(argv[next + 1]);
        auto end = value.data() + value.size();
        auto [p, error] = std::from_chars(value.data(), end, seconds);
        if (std::string_view(argv[next]) != "--seconds" || command == "release" || p != end ||
            error != std::errc{} || seconds < 1 || seconds > 300) throw std::invalid_argument(usage);
    }
    if (clockOnly && seconds > 10) throw std::invalid_argument("Clock check is limited to 10 seconds");
    for (int sig : {SIGINT, SIGTERM, SIGHUP, SIGQUIT}) std::signal(sig, stop);
    std::signal(SIGPIPE, SIG_IGN);
    std::optional<CoreMidi> midi;
    if (!dry) midi.emplace(selectSQ(endpoints(), argv[3]), command != "monitor", path);
    Logged out(midi ? &*midi : nullptr);
    if (clockOnly) {
        clockCheck(out, seconds);
        return std::cout ? 0 : 1;
    }
    std::optional<NativeMode> mode;
    if (stopping) return 1;
    if (command == "release") out.send(nativeOff);
    else if (command == "identify") out.send(identityRequest);
    else if (native) mode.emplace(out, command == "lcd-live" ? NativeEntry::live : NativeEntry::community);
    bool identified = false;
    auto checkAt = out.start + 250;
    auto sendAt = nowMs() + 100; // allow native mode to settle
    while (command != "release" && !stopping && std::cout && nowMs() < out.start + seconds * 1000) {
        if (mode && nowMs() >= sendAt) {
            panel.flushOne(out);
            sendAt = nowMs() + 10;
        }
        if (auto event = midi ? midi->receive() : std::nullopt) {
            log(event->ms - out.start, "RX", event->bytes);
            if (command == "identify" && isSQIdentity(event->bytes)) {
                identified = true;
                break;
            }
        } else if (CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.001, false) == kCFRunLoopRunFinished) {
            std::this_thread::sleep_for(1ms);
        }
        if (nowMs() >= checkAt) {
            if (midi && !midi->connected()) throw std::runtime_error("ATOM SQ disconnected");
            checkAt = nowMs() + 250;
        }
    }
    if (mode) mode->exitNativeMode();
    if (command != "monitor") std::this_thread::sleep_for(50ms);
    if (command == "identify" && !dry && !identified) throw std::runtime_error("No matching identity reply");
    return std::cout ? 0 : 1;
}
}

int main(int argc, char** argv) {
    try { return run(argc, argv); }
    catch (const std::exception& e) { std::cerr << e.what() << '\n'; return 1; }
}
