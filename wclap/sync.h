/*
    What the editor (ui.wasm) and the engine (module.wasm) exchange beside parameters and whole states. Both sides hold a
    complete QDelayAudioProcessor. The editor's never plays: it is what the editor edits and shows.

        file       both           a preset of the user, see wclap_juce/file_sync.h. To the module when one is saved or imported;
                                  back when a page opens
        view       both           ViewState: tabs and settings. Back once, when a page opens, after the presets
        status     module -> UI   Status
        spectrum   module -> UI   f32 samples for the equalizer's display, the new ones
*/

#pragma once

#include "PluginProcessor.h"

#include <wclap_juce/file_sync.h>
#include <wclap_juce/protocol.h>

#include <cstring>

namespace qdelay_sync
{
enum Frame : uint8_t
{
    kFile = juce::webclap::protocol::firstPluginType,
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
/** The folder of the User menu, see PresetMgr. */
inline juce::File getPresetFolder (const QDelayAudioProcessor& p) { return juce::File (p.presetmgr->dir); }
} // namespace qdelay_sync
