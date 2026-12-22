#pragma once

#include <cstdint>
#include <vector>

namespace sq {
using Byte = std::uint8_t;
using Message = std::vector<Byte>;

struct MidiTransport {
    virtual ~MidiTransport() = default;
    virtual void send(const Message& bytes) = 0; // throws on transport failure
};

inline const Message identityRequest{0xf0, 0x7e, 0x7f, 0x06, 0x01, 0xf7};
enum class NativeEntry { community, live };
inline const Message nativeOn{0x8f, 0, 127};
inline const Message liveNativeOn{0x8f, 0, 1};
inline const Message nativeOff{0x8f, 0, 0};

bool isSQIdentity(const Message& bytes);

// Own only a mode change we attempted. Never release from a passive monitor.
class NativeMode {
public:
    explicit NativeMode(MidiTransport& transport, NativeEntry entry = NativeEntry::community);
    ~NativeMode();
    NativeMode(const NativeMode&) = delete;
    NativeMode& operator=(const NativeMode&) = delete;
    void exitNativeMode();

private:
    MidiTransport& out;
    bool active = true;
    void cleanup() noexcept;
};
}
