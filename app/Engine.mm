#import "Engine.h"
#include "platform/Control.h"
#include "platform/MacDevices.h"
#include <atomic>
#include <mutex>
#include <thread>
#include <utility>

namespace {
using namespace sq;
using namespace std::chrono_literals;

struct State {
    bool failedToStart = false, active = false;
    uint64_t connection = 0;
    std::string message;
    Performance panel;
    bool operator==(const State&) const = default;
};

struct Request {
    SQAction action;
    uint64_t connection;
    double time;
};

struct AppDevices : MacDevices {
    std::atomic<bool> stopping = false;
    bool shutdownRequested() override { return stopping; }
};
}

@implementation SQStatus
- (instancetype)initWithState:(const State&)s {
    if ((self = [super init])) {
        _failedToStart = s.failedToStart;
        _active = s.active;
        _connection = s.connection;
        _message = @(s.message.c_str());
        _roots = s.panel.roots;
        _mode = @(s.panel.mode.c_str());
        _roll = @(s.panel.roll.c_str());
        _hold = @(s.panel.hold.c_str());
        _title = @(s.panel.title.c_str());
        _notes = @(s.panel.notes.c_str());
        _detail = @(s.panel.detail.c_str());
        _pattern = @(s.panel.pattern.c_str());
    }
    return self;
}
@end

@implementation SQEngine {
    AppDevices _devices;
    std::thread _worker;
    std::mutex _lock;
    std::optional<Request> _pending;
}

- (void)request:(SQAction)action connection:(uint64_t)connection {
    std::lock_guard lock(_lock);
    // Never let a second click replace a pending stop with a new claim.
    if (!_pending || action == SQActionDisable || _pending->action == SQActionEnable)
        _pending = Request{action, connection, nowMs()};
}

- (void)start:(void (^)(SQStatus *))update {
    [self stop];
    _pending.reset();
    _devices.stopping = false;
    _worker = std::thread([self, update] {
        pthread_setname_np("ATOM SQ Middleware MIDI");
        pthread_set_qos_class_self_np(QOS_CLASS_USER_INTERACTIVE, 0);
        auto publish = [update](const State& state) {
            SQStatus *snapshot = [[SQStatus alloc] initWithState:state];
            dispatch_async(dispatch_get_main_queue(), ^{ update(snapshot); });
        };
        @autoreleasepool {
            try {
                // Reserve the CLI's name before creating a source. The GUI never
                // accepts remote activation or termination requests.
                Control owner(service, [](Command, double) { return false; });
                PerformanceSource source(PerformanceSource::daw);
                struct Drain { ~Drain() { std::this_thread::sleep_for(50ms); } } drain;
                Player player(self->_devices, source);
                std::optional<State> last;
                State state;
                double nextDisplay = 0;
                while (!self->_devices.stopping) @autoreleasepool {
                    std::optional<Request> request;
                    {
                        std::lock_guard lock(self->_lock);
                        request = std::exchange(self->_pending, std::nullopt);
                    }
                    try {
                        if (request) {
                            state.message.clear();
                            switch (request->action) {
                            case SQActionEnable:
                                if (!player.active() && !player.enable(request->connection, request->time))
                                    state.message = "Couldn’t enable. Check the connection and try again.";
                                break;
                            case SQActionDisable: player.endVisit(); break;
                            case SQActionPanic: player.panic(); break;
                            }
                        }
                        player.poll();
                    } catch (const std::exception& error) {
                        state.message = error.what();
                    }
                    const double now = nowMs();
                    if (request || now >= nextDisplay || state.active != player.active()) {
                        state.connection = player.connection();
                        state.active = player.active();
                        state.panel = player.performance();
                        if (state != last) {
                            publish(state);
                            last = state;
                        }
                        nextDisplay = now + 33;
                    }
                    // CoreMIDI notifications and the singleton port live on this run loop.
                    CFRunLoopRunInMode(kCFRunLoopDefaultMode, player.active() ? 0.001 : 0.010, false);
                }
                player.stop();
            } catch (const std::exception& error) {
                if (!self->_devices.stopping) publish(State{true, false, 0, error.what(), {}});
                else NSLog(@"ATOM SQ Middleware shutdown: %s", error.what());
            }
        }
    });
}

- (void)stop {
    _devices.stopping = true;
    if (_worker.joinable()) _worker.join();
}
@end
