/*
    What the editor (ui.wasm) and the engine (module.wasm) exchange beside parameters and whole states. Both sides hold a
    complete QDelayAudioProcessor. The editor's never plays: it is what the editor edits and shows.

        preset     both           a preset of the user: u32 length of the file's name, the name, the file. To the module when one is
                                  saved or imported; back when a page opens
        view       both           ViewState: tabs and settings. Back once, when a page opens, after the presets
        status     module -> UI   Status
        spectrum   module -> UI   f32 samples for the equalizer's display, the new ones
*/

#pragma once

#include "PluginProcessor.h"

#include <wclap_juce/protocol.h>

#include <cstring>

namespace qdelay_sync
{
enum Frame : uint8_t
{
    kPreset = juce::webclap::protocol::firstPluginType,
    kView,
    kStatus,
    kSpectrum
};

/** False if the frame is damaged. */
template <typename T>
bool read (const void* data, size_t size, T& value)
{
    static_assert (std::is_trivially_copyable_v<T>);
    if (size != sizeof (T))
        return false;
    std::memcpy (&value, data, sizeof (T));
    return true;
}

//==============================================================================
/** What an editor that is opened again looks like. The last two are the plugin's settings. */
struct ViewState
{
    int32_t delayTab, eqTab, rightTab, drawWaveform;
    float scale;

    static ViewState of (const QDelayAudioProcessor& p) { return { p.delayTab, p.eqTab, p.rightTab, p.drawWaveform, p.scale }; }

    void applyTo (QDelayAudioProcessor& p) const
    {
        p.delayTab = juce::jlimit (0, 2, (int) delayTab);
        p.eqTab = juce::jlimit (0, 1, (int) eqTab);
        p.rightTab = (QDelayAudioProcessor::RightTab) juce::jlimit (0, 4, (int) rightTab); // 4 is the phaser
        p.drawWaveform = drawWaveform != 0;
        p.scale = juce::jlimit (1.0f, 2.0f, scale);
    }

    bool operator== (const ViewState&) const = default;
};

/** What the audio thread leaves for the editor. */
struct Status
{
    double sampleRate, secondsPerBeat;
    float left, right, ducking, unused;

    bool operator== (const Status&) const = default;
};

//==============================================================================
/** The files of the User menu. Where the file system doesn't take them they are kept in memory. Main thread. */
class UserPresets
{
public:
    explicit UserPresets (const QDelayAudioProcessor& p) : folder (p.presetmgr->dir) {}

    std::map<juce::String, juce::String> list() const
    {
        auto presets = kept;
        for (const auto& file : folder.findChildFiles (juce::File::findFiles, false, "*.xml"))
            presets[file.getFileName()] = file.loadFileAsString();
        return presets;
    }

    void add (const juce::String& name, const juce::String& contents)
    {
        if (! folder.getChildFile (name).replaceWithText (contents))
            kept[name] = contents;
    }

    static juce::MemoryBlock write (const juce::String& name, const juce::String& contents)
    {
        juce::MemoryOutputStream out;
        out.writeInt ((int) name.getNumBytesAsUTF8());
        out.write (name.toRawUTF8(), name.getNumBytesAsUTF8());
        out.write (contents.toRawUTF8(), contents.getNumBytesAsUTF8());
        return out.getMemoryBlock();
    }

    static bool read (const void* data, size_t size, juce::String& name, juce::String& contents)
    {
        juce::MemoryInputStream in (data, size, false);
        const auto length = in.readInt();
        if (length <= 0 || length > in.getNumBytesRemaining())
            return false;
        const auto* text = static_cast<const char*> (data) + 4;
        name = juce::String::fromUTF8 (text, length);
        contents = juce::String::fromUTF8 (text + length, (int) size - 4 - length);
        return name.endsWith (".xml") && name == juce::File::createLegalFileName (name);
    }

private:
    juce::File folder;
    std::map<juce::String, juce::String> kept;
};
} // namespace qdelay_sync
