#include "CoreMidi.h"
#include "Packets.h"
#include <mach/mach_time.h>
#include <array>
#include <atomic>
#include <stdexcept>
#include <utility>

namespace sq {
static void check(OSStatus status, const char* operation) {
    if (status) throw std::runtime_error(std::string(operation) + ": " + std::to_string(status));
}

// Connect to MIDIServer before enumerating: cold searches can return port
// counts before the endpoint properties are ready. CoreMIDI recommends
// keeping the last client until process exit. Ports remain session-scoped.
MIDIClientRef midiClient() {
    static const auto client = [] {
        MIDIClientRef ref{};
        check(MIDIClientCreate(CFSTR("ATOM SQ Middleware"), CoreMidi::notify, nullptr, &ref), "client");
        return ref;
    }();
    return client;
}

PerformanceSource::PerformanceSource(Visibility visibility) {
    auto name = visibility == daw ? CFSTR("ATOM SQ Middleware") : CFSTR("SQ private performance test");
    check(MIDISourceCreateWithProtocol(midiClient(), name, kMIDIProtocol_1_0, &source), "create source");
    // A persistent ID lets a DAW retain the selected port between launches.
    OSStatus status = visibility == daw
        ? MIDIObjectSetIntegerProperty(source, kMIDIPropertyUniqueID, 0x53514348) // SQCH
        : MIDIObjectSetIntegerProperty(source, kMIDIPropertyPrivate, 1);
    if (status) {
        MIDIEndpointDispose(source);
        check(status, "configure source");
    }
}

PerformanceSource::~PerformanceSource() { MIDIEndpointDispose(source); }

void PerformanceSource::send(const Message& m) {
    if (m.size() != 3 || (m[0] != 0x90 && m[0] != 0x80 &&
        !(m[0] == 0xb0 && (m[1] == 64 || m[1] == 123) && !m[2])))
        throw std::invalid_argument("Not a performance message");
    MIDIEventList list{};
    encode(&list, m);
    // Unlike MIDISendEventList, a virtual source cannot use zero for "now".
    list.packet[0].timeStamp = mach_absolute_time();
    check(MIDIReceivedEventList(source, &list), "publish performance");
}

static std::string prop(MIDIObjectRef obj, CFStringRef key) {
    CFStringRef s = nullptr;
    if (!obj || MIDIObjectGetStringProperty(obj, key, &s) || !s) return {};
    char buf[512];
    bool ok = CFStringGetCString(s, buf, sizeof(buf), kCFStringEncodingUTF8);
    CFRelease(s);
    return ok ? buf : "";
}

static SInt32 number(MIDIObjectRef obj, CFStringRef key) {
    SInt32 n = 0;
    if (obj) MIDIObjectGetIntegerProperty(obj, key, &n);
    return n;
}

std::vector<Endpoint> endpoints() {
    midiClient();
    std::vector<Endpoint> result;
    for (bool source : {true, false}) {
        auto count = source ? MIDIGetNumberOfSources() : MIDIGetNumberOfDestinations();
        for (ItemCount i = 0; i < count; ++i) {
            auto ref = source ? MIDIGetSource(i) : MIDIGetDestination(i);
            if (!ref) continue;
            MIDIEntityRef entity = 0;
            MIDIDeviceRef device = 0;
            MIDIEndpointGetEntity(ref, &entity);
            if (entity) MIDIEntityGetDevice(entity, &device);
            result.push_back({ref, entity, device, number(ref, kMIDIPropertyUniqueID), source,
                number(ref, kMIDIPropertyOffline) != 0 || number(device, kMIDIPropertyOffline) != 0,
                prop(ref, kMIDIPropertyName), prop(ref, kMIDIPropertyDisplayName),
                prop(entity, kMIDIPropertyName), prop(device, kMIDIPropertyName),
                prop(device, kMIDIPropertyManufacturer), prop(device, kMIDIPropertyModel),
                prop(device, kMIDIPropertyDriverOwner)});
        }
    }
    return result;
}

Pair selectSQ(const std::vector<Endpoint>& ports, const std::string& displayName) {
    if (displayName != "ATM SQ") throw std::invalid_argument("Specify exactly --device 'ATM SQ'");
    Pair pair{};
    for (auto& p : ports) {
        if (p.display != displayName || p.offline) continue;
        auto& slot = p.source ? pair.source : pair.dest;
        if (slot.ref) throw std::runtime_error("Ambiguous ATM SQ endpoints; refusing to connect");
        if (!p.id || !p.entity || !p.device || !p.name.empty() || !p.entityName.empty()
            || p.deviceName != "ATM SQ" || p.model != "ATM SQ" || p.manufacturer != "PreSonus"
            || p.driver != "com.apple.AppleMIDIUSBDriver")
            throw std::runtime_error("Not the verified ATOM SQ USB main port");
        slot = p;
    }
    if (!pair.source.ref || !pair.dest.ref || pair.source.entity != pair.dest.entity
        || pair.source.device != pair.dest.device)
        throw std::runtime_error("No matching online ATOM SQ USB pair");
    return pair;
}

static double milliseconds(UInt64 ticks) {
    static const double factor = [] {
        mach_timebase_info_data_t info;
        mach_timebase_info(&info);
        return double(info.numer) / info.denom / 1e6;
    }();
    return ticks * factor;
}

double nowMs() { return milliseconds(mach_absolute_time()); }

// One connected MIDI source, one polling consumer. No logging, allocations,
// rendering or MIDI sends on the CoreMIDI callback thread.
struct CoreMidi::Inbox {
    struct Item { UInt64 time; UInt32 a, b; };
    std::array<Item, 2048> items{};
    std::atomic<size_t> head{0}, tail{0};
    std::atomic<bool> overflow{false};

    void push(const MIDIEventList* list) noexcept {
        auto packet = &list->packet[0];
        for (UInt32 i = 0; i < list->numPackets; ++i, packet = MIDIEventPacketNext(packet)) {
            auto time = packet->timeStamp ? packet->timeStamp : mach_absolute_time();
            for (UInt32 j = 0; j < packet->wordCount;) {
                auto a = packet->words[j++];
                auto type = a >> 28;
                if (type == 0) continue; // utility
                if (type > 3 || (type == 3 && j == packet->wordCount)) break;
                auto b = type == 3 ? packet->words[j++] : 0;
                auto pos = head.load(std::memory_order_relaxed);
                auto next = (pos + 1) % items.size();
                if (next == tail.load(std::memory_order_acquire)) {
                    overflow = true;
                    return;
                }
                items[pos] = {time, a, b};
                head.store(next, std::memory_order_release);
            }
        }
    }

    std::optional<Item> pop() {
        if (overflow) throw std::runtime_error("MIDI input overflow; stopping");
        auto pos = tail.load(std::memory_order_relaxed);
        if (head.load(std::memory_order_acquire) == pos) return {};
        auto item = items[pos];
        tail.store((pos + 1) % items.size(), std::memory_order_release);
        return item;
    }
};

// MIDINotifyProc runs on the client run loop, not the input thread.
// Remember even a momentary offline transition if USB IDs are reused.
static std::vector<CoreMidi*> connections;

void CoreMidi::notify(const MIDINotification* event, void*) {
    MIDIObjectRef removed = 0;
    if (event->messageID == kMIDIMsgObjectRemoved) {
        removed = reinterpret_cast<const MIDIObjectAddRemoveNotification*>(event)->child;
    } else if (event->messageID == kMIDIMsgPropertyChanged) {
        auto change = reinterpret_cast<const MIDIObjectPropertyChangeNotification*>(event);
        if (!CFEqual(change->propertyName, kMIDIPropertyOffline)) return;
        removed = change->object;
    } else if (event->messageID != kMIDIMsgObjectAdded && event->messageID != kMIDIMsgSetupChanged) {
        return;
    }
    for (auto* connection : connections) {
        connection->changed = true;
        const auto& [source, dest] = connection->ports;
        if (removed && (removed == source.ref || removed == dest.ref ||
                        removed == source.entity || removed == source.device))
            connection->lost = true;
    }
}

bool CoreMidi::routesChanged() { return std::exchange(changed, false); }

CoreMidi::CoreMidi(const Pair& pair, bool allowOutput, SendPath path)
    : inbox(std::make_shared<Inbox>()), ports(pair), sendPath(path) {
    try {
        auto client = midiClient();
        auto queue = inbox; // retain across in-flight callbacks
        check(MIDIInputPortCreateWithProtocol(client, CFSTR("SQ input"), kMIDIProtocol_1_0,
            &input, ^(const MIDIEventList* list, void*) { queue->push(list); }), "input port");
        if (allowOutput)
            check(MIDIOutputPortCreate(client, CFSTR("SQ panel"), &output), "output port");
        if (!connected()) throw std::runtime_error("Device disappeared");
        check(MIDIPortConnectSource(input, ports.source.ref, nullptr), "connect");
        connections.push_back(this);
    } catch (...) {
        close();
        throw;
    }
}

void CoreMidi::close() noexcept {
    std::erase(connections, this);
    if (input) MIDIPortDispose(input);
    if (output) MIDIPortDispose(output);
}

CoreMidi::~CoreMidi() { close(); }

static bool online(const Endpoint& p) {
    MIDIEntityRef entity = 0;
    return MIDIEndpointGetEntity(p.ref, &entity) == noErr && entity == p.entity
        && number(p.ref, kMIDIPropertyUniqueID) == p.id
        && !number(p.ref, kMIDIPropertyOffline) && !number(p.device, kMIDIPropertyOffline);
}

bool CoreMidi::connected() const {
    return !lost && online(ports.source) && online(ports.dest);
}

void CoreMidi::send(const Message& m) {
    if (!output || lost || !online(ports.dest)) throw std::runtime_error("Panel output unavailable");
    check(sendMessage(output, ports.dest.ref, sendPath, m), "send");
}

std::optional<Event> CoreMidi::receive() {
    while (auto item = inbox->pop()) {
        if (auto event = decoder.accept(milliseconds(item->time), item->a, item->b))
            return event;
    }
    return {};
}
}
