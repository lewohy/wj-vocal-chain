#include "PluginEditor.h"
#include "TestSignals.h"
#include "analysis/ReferenceAnalyzer.h"
#include <cstdlib>
#include <iostream>
#include <new>

namespace
{
    thread_local bool counting = false;
    thread_local int allocations = 0;
    void note() noexcept   { if (counting) ++allocations; }
}

#if defined (__GLIBC__)
// juce::HeapBlock은 malloc을 직접 부르므로 glibc에서는 malloc 계열도 가로챔. operator new도 여기로 들어옴.
extern "C"
{
    void* __libc_malloc (size_t);
    void* __libc_calloc (size_t, size_t);
    void* __libc_realloc (void*, size_t);
    void __libc_free (void*);
    void* malloc (size_t n) noexcept               { note(); return __libc_malloc (n); }
    void* calloc (size_t n, size_t m) noexcept     { note(); return __libc_calloc (n, m); }
    void* realloc (void* p, size_t n) noexcept     { note(); return __libc_realloc (p, n); }
    void free (void* p) noexcept                   { if (p != nullptr) note(); __libc_free (p); }
}
#else
void* operator new (size_t n)
{
    note();
    if (auto* p = std::malloc (n))
        return p;
    throw std::bad_alloc();
}
void operator delete (void* p) noexcept           { note(); std::free (p); }
void operator delete (void* p, size_t) noexcept   { note(); std::free (p); }
#endif

refvox::test::AllocationCounter::AllocationCounter()    { allocations = 0; counting = true; }
refvox::test::AllocationCounter::~AllocationCounter()   { counting = false; }
int refvox::test::AllocationCounter::count() const      { return allocations; }

int main (int argc, char* argv[])
{
    const juce::ScopedJuceInitialiser_GUI initialiser;

    // 에디터 화면을 PNG로 저장함: RefVoxTests --snapshot <폴더>
    if (argc == 3 && juce::String (argv[1]) == "--snapshot")
    {
        using namespace refvox;
        const juce::File folder { juce::String::fromUTF8 (argv[2]) };
        RefVoxProcessor processor;
        processor.prepareToPlay (48000.0, 512);
        test::set (processor, P::ls_gain, 2.0f);
        const auto dry = test::syntheticVocal (48000.0, 15.0, 1);
        ReferenceProfile reference, source;
        PassThroughIsolator whole;
        {
            RefVoxProcessor maker;
            maker.applyFactoryPreset (4);
            maker.prepareToPlay (48000.0, 512);
            const auto wet = test::render (maker, dry);
            const auto a = ReferenceAnalyzer::analyze (test::toAudio (wet[0], wet[1], 48000.0), whole, reference, [] { return false; });
            const auto b = ReferenceAnalyzer::analyze (test::toAudio (dry, dry, 48000.0), whole, source, [] { return false; });
            if (a.failed() || b.failed())
                return 1;
        }
        processor.engine.setProfiles (reference, source);
        processor.recomputeMatch();
        test::render (processor, dry);
        std::unique_ptr<juce::AudioProcessorEditor> editor (processor.createEditorAndMakeActive());
        auto* e = dynamic_cast<RefVoxEditor*> (editor.get());
        for (const int page : { 1, 3, 7, 8 })
        {
            e->selectPage (page);
            juce::MessageManager::getInstance()->runDispatchLoopUntil (150);
            juce::PNGImageFormat png;
            juce::FileOutputStream stream (folder.getChildFile ("page" + juce::String (page) + ".png"));
            stream.setPosition (0);
            stream.truncate();
            png.writeImageToStream (e->createComponentSnapshot (e->getLocalBounds()), stream);
        }
        return 0;
    }

    juce::UnitTestRunner runner;
    runner.setAssertOnFailure (false);
    if (argc > 1)
        runner.runTestsInCategory (argv[1], 1234);
    else
        for (auto& category : juce::UnitTest::getAllCategories())
            runner.runTestsInCategory (category, 1234);

    int failures = 0, passes = 0;
    for (int i = 0; i < runner.getNumResults(); ++i)
    {
        failures += runner.getResult (i)->failures;
        passes += runner.getResult (i)->passes;
    }
    std::cout << passes << " passed, " << failures << " failed\n";
    return failures > 0 || passes == 0 ? 1 : 0;
}
