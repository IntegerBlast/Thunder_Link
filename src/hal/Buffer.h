/*
 * Buffer.h
 *
 *  Created on: 20.08.2020
 *      Author: Max Zuidberg
 *
 * ESP32 port: force-inlined because it is used by IRAM interrupts. No virtual
 * destructor (vtables are in flash).
 */

#ifndef BUFFER_H_
#define BUFFER_H_


#include <stdint.h>
#include <stdbool.h>


#define BUFFER_INLINE inline __attribute__((always_inline))

template <class T, uint32_t size>
class Buffer
{
public:
    BUFFER_INLINE void add(T data)
    {
        buffer[writeIndex] = data;
        uint32_t next = (writeIndex + 1) % size;
        if (next == readIndex)
        {
            // Full, drop oldest.
            readIndex = (readIndex + 1) % size;
        }
        writeIndex = next;
    };
    BUFFER_INLINE void remove()
    {
        if (readIndex != writeIndex)
        {
            readIndex = (readIndex + 1) % size;
        }
    };
    BUFFER_INLINE void flush()
    {
        readIndex = writeIndex;
    }
    BUFFER_INLINE uint32_t level()
    {
        uint32_t w = writeIndex;
        uint32_t r = readIndex;
        return (w >= r) ? (w - r) : (size + w - r);
    };
    BUFFER_INLINE uint32_t avail()
    {
        return size - level() - 1;
    };
    BUFFER_INLINE T peek()
    {
        return buffer[readIndex];
    };
    BUFFER_INLINE T read()
    {
        T data = peek();
        remove();
        return data;
    };
    static constexpr uint32_t sze = size;
private:
    volatile T buffer[size] = {};
    volatile uint32_t readIndex = 0, writeIndex = 0;
};

#endif /* BUFFER_H_ */
