#pragma once
#include <juce_core/juce_core.h>
#include <stdexcept>

namespace SeparatorResources
{
    // JUCE resolves the plugin module here, not the DAW executable.
    inline juce::File getDirectory()
    {
        const juce::File module{juce::File::getSpecialLocation(juce::File::currentExecutableFile)};
        const juce::File besideExecutable{
            module.getParentDirectory().getChildFile("MixPluginResources")
        };
        if (besideExecutable.isDirectory())
            return besideExecutable;

        // macOS .app/.component/.vst3 and Windows .vst3:
        // Contents/MacOS (or x86_64-win)/binary -> Contents/Resources.
        const juce::File inBundle{
            module.getParentDirectory().getParentDirectory()
                .getChildFile("Resources/MixPluginResources")
        };
        if (inBundle.isDirectory())
            return inBundle;

        throw std::runtime_error("Missing MixPluginResources. Rebuild or reinstall the complete plugin bundle.");
    }

    inline juce::File getTool(const juce::String& name)
    {
        juce::String executable{name};
       #if JUCE_WINDOWS
        executable += ".exe";
       #endif
        return getDirectory().getChildFile("tools").getChildFile(executable);
    }

    inline juce::File getModel(const juce::String& name)
    {
        return getDirectory().getChildFile("models").getChildFile(name);
    }

    inline juce::File getOutputRoot()
    {
        juce::File userData{juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)};
       #if JUCE_MAC
        userData = userData.getChildFile("Application Support");
       #endif
        return userData.getChildFile("Juice/stems");
    }
}
