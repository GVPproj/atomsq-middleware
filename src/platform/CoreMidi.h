#pragma once
#include "Packets.h"
#include <memory>
#include <optional>
#include <string>

namespace sq {
struct Endpoint {
    MIDIEndpointRef ref;
    MIDIEntityRef entity;
    MIDIDeviceRef device;
    MIDIUniqueID id;
    bool source, offline;
    std::string name, display, entityName, deviceName, manufacturer, model, driver;
};
struct Pair {
    Endpoint source, dest;
    bool samePorts(const Pair& other) const {
        return source.ref == other.source.ref && dest.ref == other.dest.ref &&
               source.id == other.source.id && dest.id == other.dest.id &&
               source.entity == other.source.entity && source.device == other.source.device;
    }
};

std::vector<Endpoint> endpoints();
Pair selectSQ(const std::vector<Endpoint>& ports, const std::string& displayName);

double nowMs();

class PerformanceSource final : public MidiTransport {
public:
    enum Visibility { daw, privateTest };
    explicit PerformanceSource(Visibility visibility);
    ~PerformanceSource() override;
    PerformanceSource(const PerformanceSource&) = delete;
    PerformanceSource& operator=(const PerformanceSource&) = delete;
    MIDIEndpointRef endpoint() const { return source; }
    void send(const Message& bytes) override;
private:
    MIDIEndpointRef source{};
};

struct ControllerPort : MidiTransport {
    virtual bool connected() const = 0;
    virtual bool routesChanged() = 0;
    virtual std::optional<Event> receive() = 0;
};

class CoreMidi final : public ControllerPort {
public:
    CoreMidi(const Pair& pair, bool allowOutput, SendPath path);
    ~CoreMidi() override;
    CoreMidi(const CoreMidi&) = delete;
    CoreMidi& operator=(const CoreMidi&) = delete;
    bool connected() const override;
    bool routesChanged() override;
    std::optional<Event> receive() override;
    void send(const Message& bytes) override;

private:
    friend MIDIClientRef midiClient();
    static void notify(const MIDINotification*, void*);
    bool changed = false, lost = false;
    struct Inbox;
    std::shared_ptr<Inbox> inbox;
    Pair ports;
    const SendPath sendPath;
    MIDIPortRef input = 0, output = 0;
    Decoder decoder;
    void close() noexcept;
};
}
