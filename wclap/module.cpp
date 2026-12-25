/*
    QDelay as module.wasm: the original's processor, wrapped by the kit's plugin.cpp. QDELAY_HEADLESS leaves out the editor,
    which is ui.wasm (editor.cpp). sync.h lists what the two exchange beside parameters and states.
*/

#include "sync.h"

#include <wclap_juce/plugin.h>

#include <clap/plugin-features.h>

namespace
{
using namespace qdelay_sync;

/** Runs on the main thread, while the audio thread may be processing. */
struct Page final : wclap_juce::PageExtension
{
    void receive (juce::AudioProcessor& processor, std::uint8_t type, const void* payload, std::size_t size) override
    {
        auto& p = static_cast<QDelayAudioProcessor&> (processor);

        if (type == kFile)
        {
            getFiles (p).receive (payload, size);
        }
        else if (type == kView)
        {
            if (ViewState view {}; read (payload, size, view))
            {
                const auto before = ViewState::of (p);
                view.applyTo (p);
                if (p.scale != before.scale || p.drawWaveform != (before.drawWaveform != 0))
                    p.saveSettings();
            }
        }
    }

    void opened() override { justOpened = true; }

    void update (juce::AudioProcessor& processor, const Sender& send) override
    {
        auto& p = static_cast<QDelayAudioProcessor&> (processor);
        const auto size = p.eqFFTBuffer.size();
        const auto end = p.eqFFTWriteIndex % size; // the audio thread wraps it after it has counted

        if (std::exchange (justOpened, false))
        {
            getFiles (p).forget();
            sendingFiles = true;
        }

        if (sendingFiles)
        {
            if (! getFiles (p).sendChanges ([&] (const auto& frame) { send (kFile, frame.data(), frame.size()); }, 1 << 20))
                return;

            sendingFiles = false;
            const auto view = ViewState::of (p);
            send (kView, &view, sizeof (view));
            sentStatus = {};
            spectrumPosition = end;
        }

        const Status status { p.srate, p.secondsPerBeat, p.rmsLeft.load(), p.rmsRight.load(), p.duckEnv.load(), 0.0f };
        if (status != sentStatus)
        {
            sentStatus = status;
            send (kStatus, &status, sizeof (status));
        }

        if (! p.drawWaveform || p.rightTab != QDelayAudioProcessor::EQ)
        {
            spectrumPosition = end;
            return;
        }

        spectrum.clear();
        for (; spectrumPosition != end; spectrumPosition = (spectrumPosition + 1) % size)
            spectrum.push_back (p.eqFFTBuffer[spectrumPosition]);
        if (! spectrum.empty())
            send (kSpectrum, spectrum.data(), spectrum.size() * sizeof (float));
    }

private:
    wclap_juce::FileSync& getFiles (const QDelayAudioProcessor& p)
    {
        if (files == nullptr)
            files = std::make_unique<wclap_juce::FileSync> (getPresetFolder (p));
        return *files;
    }

    std::unique_ptr<wclap_juce::FileSync> files;
    std::vector<float> spectrum;
    Status sentStatus {};
    size_t spectrumPosition = 0;
    bool justOpened = false, sendingFiles = false;
};
} // namespace

std::unique_ptr<wclap_juce::PageExtension> wclap_juce::createPageExtension() { return std::make_unique<Page>(); }

const wclap_juce::PluginInfo& wclap_juce::getPluginInfo()
{
    static const char* const features[] = { CLAP_PLUGIN_FEATURE_AUDIO_EFFECT, CLAP_PLUGIN_FEATURE_DELAY, nullptr };

    static const PluginInfo info {
        "com.tilr.qdelay", // the original's bundle id, it has no CLAP
        "QDelay",
        "Tilr",
        "https://github.com/tiagolr/qdelay",
        JucePlugin_VersionString,
        "Stereo dual delay with diffusion, saturation, tape, pitch shift, phaser and ducking",
        features,
        "/ui/index.html",
        PLUG_WIDTH,
        PLUG_HEIGHT
    };

    return info;
}
