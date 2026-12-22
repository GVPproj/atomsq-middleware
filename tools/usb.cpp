// Configuration descriptor only: no USBDeviceOpen, interface claim or device request.
#include <CoreFoundation/CoreFoundation.h>
#include <IOKit/IOCFPlugIn.h>
#include <IOKit/usb/IOUSBLib.h>
#include <cstdio>

static int word(const UInt8* p) {
    return p[0] | (p[1] << 8);
}

static bool describe(io_service_t device) {
    IOCFPlugInInterface** plugin = nullptr;
    SInt32 score = 0;
    if (IOCreatePlugInInterfaceForService(device, kIOUSBDeviceUserClientTypeID,
            kIOCFPlugInInterfaceID, &plugin, &score) != kIOReturnSuccess) return false;
    IOUSBDeviceInterface** usb = nullptr;
    auto query = (*plugin)->QueryInterface(plugin, CFUUIDGetUUIDBytes(kIOUSBDeviceInterfaceID),
                                          reinterpret_cast<LPVOID*>(&usb));
    (*plugin)->Release(plugin);
    if (query != S_OK || !usb) return false;

    IOUSBConfigurationDescriptorPtr desc = nullptr;
    auto result = (*usb)->GetConfigurationDescriptorPtr(usb, 0, &desc);
    bool valid = result == kIOReturnSuccess && desc && desc->bLength >= 9;
    if (valid) {
        auto p = reinterpret_cast<const UInt8*>(desc);
        int left = word(p + 2);
        printf("194F:020A configuration %u, %u interfaces, %d bytes\n", p[5], p[4], left);
        bool streaming = false;
        while (left >= 2 && p[0] >= 2 && p[0] <= left) {
            if (p[1] == 4 && p[0] >= 9) {
                streaming = p[5] == 1 && p[6] == 3;
                printf("interface %u alt %u class %02X/%02X/%02X endpoints %u\n",
                       p[2], p[3], p[5], p[6], p[7], p[4]);
            }
            // USB-MIDI 1.0 §§6.1–6.2. Only report the string index, not its content.
            if (streaming && p[1] == 0x24 && p[0] >= 6 && (p[2] == 2 || p[2] == 3))
                printf("  %s jack %u %s, string index %u\n", p[3] == 1 ? "embedded" : "external",
                       p[4], p[2] == 2 ? "IN" : "OUT", p[p[0] - 1]);
            if (p[1] == 5 && p[0] >= 7)
                printf("  %02X %s %s max packet %d interval %u\n", p[2],
                       (p[2] & 128) ? "IN" : "OUT", (p[3] & 3) == 2 ? "bulk" : "other",
                       word(p + 4), p[6]);
            if (streaming && p[1] == 0x25 && p[0] >= 4 && p[2] == 1 && p[3] <= p[0] - 4)
                for (int i = 0; i < p[3]; ++i)
                    printf("    cable %d: embedded jack %u\n", i, p[4 + i]);
            left -= p[0];
            p += p[0];
        }
        valid = left == 0;
    }
    (*usb)->Release(usb);
    return valid;
}

int main() {
    auto match = IOServiceMatching(kIOUSBDeviceClassName);
    if (!match) return 1;
    int vid = 0x194f, pid = 0x020a;
    auto vendor = CFNumberCreate(nullptr, kCFNumberIntType, &vid);
    auto product = CFNumberCreate(nullptr, kCFNumberIntType, &pid);
    CFDictionarySetValue(match, CFSTR("idVendor"), vendor);
    CFDictionarySetValue(match, CFSTR("idProduct"), product);
    CFRelease(vendor);
    CFRelease(product);
    auto device = IOServiceGetMatchingService(kIOMainPortDefault, match);
    if (!device) {
        fprintf(stderr, "No 194F:020A USB device found.\n");
        return 1;
    }
    bool ok = describe(device);
    IOObjectRelease(device);
    if (!ok) fprintf(stderr, "Configuration unavailable or malformed.\n");
    return ok ? 0 : 1;
}
