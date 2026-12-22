#include "Player.h"
#include <algorithm>
#include <stdexcept>

namespace sq {
static SongTime timeUs(double ms) {
    return SongTime{static_cast<SongTime::rep>(ms * 1000)};
}

Player::Player(Devices& devices, MidiTransport& daw, PlayOptions options)
    : devices(devices), daw(daw), preview(options.preview) {
    if (options.seconds) {
        if (!arm()) throw std::runtime_error("No verified ATM SQ pair");
        deadline = armedAt + *options.seconds * 1000;
    }
}

bool Player::arm(double requestedAt) {
    if (finished() || visit) return false;
    validate();
    if (!port) return false;
    armedAt = devices.timeMs();
    // Leave headroom for the reply before the two-second IPC timeout.
    if (!(requestedAt <= armedAt && armedAt - requestedAt < 1000)) return false;
    visit.emplace(static_cast<MidiTransport&>(*this), daw, preview);
    return true;
}

bool Player::enable(uint64_t expected, double requestedAt) {
    if (!expected || expected != connection() || finished() || visit) return false;
    validate();
    double now = devices.timeMs();
    if (expected != connection() || devices.shutdownRequested() ||
        !(requestedAt <= now && now - requestedAt < 1000)) return false;
    visit.emplace(static_cast<MidiTransport&>(*this), daw, preview);
    try {
        visit->enter(timeUs(now));
        armedAt = devices.timeMs(); // Exclude local-mode input queued during the claim.
    } catch (...) {
        endVisit();
        throw;
    }
    return true;
}

void Player::panic() {
    if (!active()) return;
    try {
        visit->panic(timeUs(devices.timeMs()));
    } catch (...) {
        endVisit();
        throw;
    }
}

void Player::send(const Message& message) {
    if (message == nativeOff && !port->connected()) return;
    port->send(message);
}

void Player::endVisit() {
    if (!visit) return;
    try {
        visit->stop();
    } catch (...) {
        visit.reset();
        throw;
    }
    visit.reset();
}

void Player::stop() {
    stopped = true;
    endVisit();
}

void Player::disconnect() {
    endVisit();
    port.reset();
}

void Player::validate() {
    nextScan = devices.timeMs() + 500;
    Pair pair;
    try {
        pair = selectSQ(devices.scan(), "ATM SQ");
    } catch (const std::runtime_error&) {
        if (deadline) throw;
        disconnect();
        return;
    }
    if (port && pair.samePorts(current) && port->connected()) return;
    if (deadline && port) throw std::runtime_error("ATM SQ changed");
    disconnect();
    current = pair;
    port = devices.open(pair);
    ++generation;
}

void Player::poll() try {
    if (finished()) return;
    const double now = devices.timeMs();
    if (deadline && now >= *deadline) return stop();
    bool changed = port && port->routesChanged();
    if (port && (visit || changed || now >= nextCheck)) {
        nextCheck = now + 50;
        if (!port->connected()) {
            if (deadline) throw std::runtime_error("ATOM SQ disconnected");
            disconnect();
            nextScan = now + 500;
            return;
        }
    }
    if (changed || now >= nextScan) validate();
    if (!port) return;
    input.clear();
    while (auto event = port->receive()) {
        if (!visit || event->ms <= armedAt) continue;
        if (input.size() >= 256 || devices.timeMs() - event->ms > 100)
            throw std::runtime_error("Excessive or stale MIDI input");
        input.push_back({timeUs(event->ms), std::move(event->bytes)});
    }
    if (!visit) return;
    // A second device can appear after arming. Recheck before a local
    // key release could complete the activation gesture.
    if (!visit->active() && std::any_of(input.begin(), input.end(), [](auto& event) {
        auto& m = event.bytes;
        return m.size() == 3 && m[0] == 0xb2 && m[2] == 0;
    })) {
        validate();
        if (!visit) return;
    }
    const double tick = devices.timeMs();
    if (devices.shutdownRequested() || (deadline && tick >= *deadline)) return stop();
    if (!deadline && !visit->active() && tick >= armedAt + 30000) return visit.reset();
    visit->update(timeUs(tick), input);
    if (visit->finished()) visit.reset();
} catch (...) {
    nextScan = devices.timeMs() + 500;
    disconnect();
    throw;
}
}
