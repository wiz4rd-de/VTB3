// N-2 (speed, hidden `perf` test) and N-3 (no allocation in processBlock).

#include "../source/PluginProcessor.h"
#include "support/AllocationCounter.h"
#include "support/Fixtures.h"

#include <catch2/catch_test_macros.hpp>
#include <tmpl_test/OfflineRenderer.h>

#include <chrono>

using namespace vtb3;
using namespace vtb3::test;

namespace
{
/** Counts heap allocations inside processBlock (AC-N-3.1). */
class CountingProcessor final : public VTB3AudioProcessor
{
public:
    void processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi) override
    {
        const AllocationCountingScope scope;
        VTB3AudioProcessor::processBlock(buffer, midi);
    }
    using VTB3AudioProcessor::processBlock;
};

const auto freshLayout =
    tmpl_test::makeLayout({}, { juce::AudioChannelSet::stereo(), juce::AudioChannelSet::stereo() });

/** First render of N-2: 10 s of the demo Pattern Running in Pattern Play, 48 kHz, 64-sample blocks. */
juce::AudioBuffer<float> renderDemoPattern(VTB3AudioProcessor& processor)
{
    tmpl_test::OfflineRenderer renderer(processor, freshLayout, 48000.0, { 64 });
    processor.getPanelInput().pointerDown(Control::runStop);
    renderer.render({}, {}, 64);
    processor.getPanelInput().pointerUp(Control::runStop);
    return renderer.render({}, {}, 48000 * 10 - 64);
}

/** Second render of N-2: 200 ms of one C Note, then 10 s Stopped. */
juce::AudioBuffer<float> renderNoteThenSilence(VTB3AudioProcessor& processor)
{
    tmpl_test::OfflineRenderer renderer(processor, freshLayout, 48000.0, { 64 });
    juce::MidiBuffer midi;
    midi.addEvent(juce::MidiMessage::noteOn(1, 36, static_cast<juce::uint8>(80)), 0);
    midi.addEvent(juce::MidiMessage::noteOff(1, 36), 9600);
    return renderer.render({}, midi, 9600 + 48000 * 10);
}
} // namespace

namespace
{
void* volatile allocationSink = nullptr;
}

TEST_CASE("VTB3: the allocation counter counts only while enabled", "[support]")
{
    // Explicit calls of the allocation functions: a new-expression whose result does not escape may be
    // elided by the compiler (C++14 [expr.new]), which Clang and newer GCC do, so it cannot test the counter.
    resetAllocationCount();
    {
        const AllocationCountingScope scope;
        void* p = ::operator new(sizeof(int));
        void* q = ::operator new[](4 * sizeof(double));
        allocationSink = p;
        allocationSink = q;
        ::operator delete(p);
        ::operator delete[](q);
    }
    CHECK(allocationCount() == 2);
    void* r = ::operator new(sizeof(int));
    allocationSink = r;
    ::operator delete(r);
    CHECK(allocationCount() == 2);
    resetAllocationCount();
}

TEST_CASE("AC-N-3.1 no heap allocation inside processBlock during the demo render", "[realtime]")
{
    CountingProcessor processor;
    resetAllocationCount();
    renderDemoPattern(processor);
    CHECK(allocationCount() == 0);
    resetAllocationCount();

    // Beyond the criterion: the second render of N-2 (MIDI note, then Stopped) does not allocate either.
    CountingProcessor midiProcessor;
    renderNoteThenSilence(midiProcessor);
    CHECK(allocationCount() == 0);
    resetAllocationCount();
}

TEST_CASE("AC-N-2.1 rendering speed", "[.perf]")
{
    using clock = std::chrono::steady_clock;
    {
        VTB3AudioProcessor processor;
        const auto start = clock::now();
        renderDemoPattern(processor);
        const std::chrono::duration<double> elapsed = clock::now() - start;
        CAPTURE(elapsed.count());
        CHECK(elapsed.count() <= 2.0);
    }
    {
        VTB3AudioProcessor processor;
        const auto start = clock::now();
        renderNoteThenSilence(processor);
        const std::chrono::duration<double> elapsed = clock::now() - start;
        CAPTURE(elapsed.count());
        CHECK(elapsed.count() <= 2.0);
    }
}
