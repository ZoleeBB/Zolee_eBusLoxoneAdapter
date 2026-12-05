#pragma once

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace LoxoneWire {
// The C6 and the Miniserver value table both use little-endian IEEE-754 doubles.
struct ValueState {
    bool seen{}, pending{};
    double input{};

    void observe(double value, bool applyInitial = false) {
        if (!std::isfinite(value)) return;
        if (seen ? input != value : applyInitial) pending = true;
        input = value;
        seen = true;
    }
};

inline bool binaryLevel(double value) { return value == 0.0 || value == 1.0; }

enum class Result { Error, More, Reply, Values };
class Stream {
public:
    // The IDF reports the *whole* RFC6455 frame length on every partial read.
    // Continuation opcode is used for subsequent RFC6455 frames, not TCP chunks.
    template <class Stage>
    Result feed(const uint8_t* bytes, size_t count, unsigned frameLength, int opcode,
                bool fin, Stage stage) {
        if (!count || frameLength < count || frameLength > maxEventBytes) return Result::Error;
        if (!remainingFrame) {
            if (inMessage ? opcode != 0 : (opcode != 1 && opcode != 2)) return Result::Error;
            if (type < 0 && !inMessage && opcode != 2) return Result::Error;
            remainingFrame = frameLength;
            inMessage = true;
        }
        size_t limit = type < 0 ? sizeof(header) : expected;
        if (count > remainingFrame || used > limit || count > limit - used) return Result::Error;
        remainingFrame -= count;
        if (type < 0) std::memcpy(header + used,bytes,count);
        else if (type == 0) std::memcpy(text + used,bytes,count);
        else if (type == 2) {
            for (size_t i = 0; i < count; ++i) {
                record[(used+i) % sizeof(record)] = bytes[i];
                if ((used+i+1) % sizeof(record) == 0) stage(record);
            }
        }
        used += count;
        if (remainingFrame || !fin) return Result::More;
        inMessage = false;
        if (used != limit) return Result::Error;
        used = 0;
        if (type < 0) {
            if (header[0] != 3 || header[1] == 5) return Result::Error;
            if (header[2] & 0x80) return Result::More;  // exact header follows
            expected = uint32_t(header[4]) | uint32_t(header[5])<<8 |
                       uint32_t(header[6])<<16 | uint32_t(header[7])<<24;
            if (expected > maxEventBytes || (header[1]==0 && expected >= sizeof(text)) ||
                (header[1]==2 && expected % sizeof(record)) || (header[1]==6 && expected))
                return Result::Error;
            if (expected) type = header[1];
            return Result::More;
        }
        int complete = type;
        type = -1;
        if (complete == 2) return Result::Values;
        if (complete != 0) return Result::More;
        text[expected] = '\0';
        return Result::Reply;
    }

    const char* reply() const { return text; }
    size_t size() const { return expected; }

private:
    static constexpr unsigned maxEventBytes = 512 * 1024;
    int type{-1};
    unsigned expected{}, used{}, remainingFrame{};
    bool inMessage{};
    uint8_t header[8]{}, record[24]{};
    char text[3072]{};
};
}
