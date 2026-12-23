#pragma once
#include <atomic>

// Lifetime counters. Only the editor formats them. No text or locks on the audio thread.
struct TransportDiagnostics {
    std::atomic<unsigned> submitted{0}, lateBlocks{0}, rateHz{0}, blockSize{0};
    std::atomic<unsigned> hostSysExDrops{0}, deferredBlocks{0}, deferredOverflows{0};
    std::atomic<unsigned> sysexOverflows{0}, staleBatches{0}, storageWaits{0}, bufferGrowths{0};
};
