#include "analysis/ReferenceAnalyzer.h"
#include <iostream>

namespace
{
    int usage()
    {
        std::cerr << "usage: refvox-analyze <audio file> [--mix | --external] [--name <label>] [-o <profile.json>]\n"
                     "  --mix       the file contains a backing track; use the built-in centre mask\n"
                     "  --external  the file is a vocal stem made by a separation model\n";
        return 2;
    }
}

/** 플러그인과 같은 분석 코드로 프로필 JSON을 만드는 명령줄 도구. */
int main (int argc, char* argv[])
{
    juce::StringArray arguments;
    for (int i = 1; i < argc; ++i)
        arguments.add (juce::String::fromUTF8 (argv[i]));

    juce::String input, output, name;
    bool mix = false, external = false;
    for (int i = 0; i < arguments.size(); ++i)
    {
        const auto& a = arguments[i];
        if (a == "--mix")                                       mix = true;
        else if (a == "--external")                             external = true;
        else if (a == "--name" && i + 1 < arguments.size())     name = arguments[++i];
        else if (a == "-o" && i + 1 < arguments.size())         output = arguments[++i];
        else if (! a.startsWith ("-") && input.isEmpty())       input = a;
        else                                                    return usage();
    }
    if (input.isEmpty() || (mix && external))
        return usage();

    const auto resolve = [] (const juce::String& path) { return juce::File::getCurrentWorkingDirectory().getChildFile (path); };
    const auto never = [] { return false; };

    refvox::DecodedAudio audio;
    auto result = refvox::AudioDecoder().decode (resolve (input), audio, never);
    refvox::ReferenceProfile profile;
    if (result.wasOk())
    {
        refvox::PassThroughIsolator whole (external ? "external" : "none");
        refvox::CenterMaskIsolator centre;
        refvox::VocalIsolator& isolator = mix ? static_cast<refvox::VocalIsolator&> (centre) : whole;
        result = refvox::ReferenceAnalyzer::analyze (audio, isolator, profile, never);
    }
    if (result.failed())
    {
        std::cerr << result.getErrorMessage() << '\n';
        return 1;
    }

    profile.sourceName = name.isNotEmpty() ? name : resolve (input).getFileName();
    if (output.isEmpty())
        std::cout << profile.toJson() << '\n';
    else if (! resolve (output).replaceWithText (profile.toJson() + "\n"))
    {
        std::cerr << "cannot write " << output << '\n';
        return 1;
    }
    return 0;
}
