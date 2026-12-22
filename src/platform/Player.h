#pragma once
#include "CoreMidi.h"
#include "PlayOptions.h"
#include "hardware/SongSession.h"

namespace sq {
struct Devices {
    virtual ~Devices() = default;
    virtual bool shutdownRequested() = 0;
    virtual double timeMs() = 0;
    virtual std::vector<Endpoint> scan() = 0;
    virtual std::unique_ptr<ControllerPort> open(const Pair& pair) = 0;
};

// One DAW source outlives every USB connection and Song visit.
class Player : private MidiTransport {
public:
    Player(Devices& devices, MidiTransport& daw, PlayOptions options = {});
    void stop();
    bool finished() const { return stopped || (deadline && !visit); }
    bool active() const { return visit && visit->active(); }
    void poll();
    bool arm() { return arm(devices.timeMs()); }
    bool arm(double requestedAt);

    // Direct entry requires a fresh click for this specific USB connection.
    uint64_t connection() const { return port ? generation : 0; }
    bool enable(uint64_t connection, double requestedAt);
    void panic();
    void endVisit();
    Performance performance() const { return active() ? visit->performance() : Performance{}; }
private:
    Devices& devices;
    MidiTransport& daw;
    bool preview, stopped = false;
    std::optional<double> deadline;
    void send(const Message& message) override;
    double nextScan = 0, nextCheck = 0;
    double armedAt = 0;
    Pair current{};
    uint64_t generation = 0;
    void validate();
    void disconnect();
    std::unique_ptr<ControllerPort> port;
    std::optional<SongSession> visit;
    std::vector<ControllerInput> input;
};
}
