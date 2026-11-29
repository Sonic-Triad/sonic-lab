#pragma once

#include <array>
#include <atomic>
#include <juce_core/juce_core.h>

// Single-producer/single-consumer handoff of gain reduction from the audio
// thread to the editor. The latest value is a relaxed atomic so the needle
// never stalls when the trace FIFO is full. The trace is one sample per block;
// unread samples are dropped, same contract as SpectrumTap.
class GainReductionTap
{
public:
    static constexpr int capacity = 512;

    // Audio thread. grDb is negative when the compressor is reducing gain.
    void pushDb (float grDb) noexcept
    {
        latest.store (grDb, std::memory_order_relaxed);

        const auto scope = fifo.write (1);

        if (scope.blockSize1 > 0)
            buffer[static_cast<size_t> (scope.startIndex1)] = grDb;
        else if (scope.blockSize2 > 0)
            buffer[static_cast<size_t> (scope.startIndex2)] = grDb;
    }

    // Message thread.
    float loadDb() const noexcept
    {
        return latest.load (std::memory_order_relaxed);
    }

    template <typename Consumer>
    void pullTrace (Consumer&& consume)
    {
        const auto scope = fifo.read (fifo.getNumReady());

        if (scope.blockSize1 > 0)
            consume (buffer.data() + scope.startIndex1, scope.blockSize1);

        if (scope.blockSize2 > 0)
            consume (buffer.data() + scope.startIndex2, scope.blockSize2);
    }

    // Audio is stopped. Not safe against a concurrent push or pull.
    void reset() noexcept
    {
        fifo.reset();
        latest.store (0.0f, std::memory_order_relaxed);
    }

private:
    juce::AbstractFifo fifo { capacity };
    std::array<float, static_cast<size_t> (capacity)> buffer {};
    std::atomic<float> latest { 0.0f };
};
