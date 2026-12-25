/*
    QDelay's editor as ui.wasm.

    The original editor runs on the original's processor, which never processes audio here. The kit's bridge carries the
    parameters and the states that the host loads. The rest is the glue in this file, once per frame, see sync.h:

      - followModule() brings what only happens when audio is processed: the tempo, the levels and the spectrum
      - sendEdits() finds what the user has changed beside parameters: presets, tabs, the menu's settings

    The exports at the end are called from webclap-ui.js.
*/

#include <emscripten.h>

#include <wclap_juce/editor.h>
#include <wclap_juce/editor_bridge.h>

#include "PluginEditor.h"
#include "PluginProcessor.h"
#include "WebFonts.h"
#include "sync.h"

EM_JS (void, wclap_js_send, (const void* data, int size), {
    const host = Module["webclapHost"];
    if (host && host.send) host.send (HEAPU8.slice (data, data + size));
});

namespace
{
using namespace qdelay_sync;

/** The processor says when a state was loaded, which here is a preset that the user has chosen. */
struct LoadListener final : juce::ChangeListener
{
    void changeListenerCallback (juce::ChangeBroadcaster*) override { loaded = true; }
    bool loaded = false;
};

struct App
{
    std::unique_ptr<juce::ScopedJuceInitialiser_GUI> juce;
    std::unique_ptr<QDelayAudioProcessor> processor;
    std::unique_ptr<juce::webclap::ProcessorBridge> bridge;
    std::unique_ptr<juce::AudioProcessorEditor> editor;
    LoadListener loads;

    // what the module has
    ViewState view {};
    juce::String presetName;
    std::map<juce::String, juce::String> presets;

    Status status {};
    bool viewReceived = false, statusReceived = false;
    float scale = 1.0f;
    juce::Rectangle<int> windowSize;
    double pixelRatio = 1.0, startTime = -1.0, lastScan = 0.0;
};

App* app = nullptr;

void sendToHost (const void* data, size_t size) { wclap_js_send (data, (int) size); }

//==============================================================================
/** With the UI scale. */
void reportSize()
{
    if (const auto size = app->editor->getPeer()->getBounds().withZeroOrigin(); size != app->windowSize)
    {
        app->windowSize = size;
        app->bridge->sendResize (size.getWidth(), size.getHeight());
    }
}

void createEditor()
{
    auto& p = *app->processor;
    app->editor.reset (p.createEditorIfNeeded());
    app->editor->setTopLeftPosition (0, 0);
    app->scale = p.scale;
    juce::webclap::setDesktop (juce::roundToInt ((float) PLUG_WIDTH * p.scale), juce::roundToInt ((float) PLUG_HEIGHT * p.scale), app->pixelRatio);

    app->editor->addToDesktop (0);
    app->editor->setVisible (true);
    reportSize();
}

void followSize()
{
    if (app->processor->scale != app->scale)
    {
        // JUCE has kept the window's size and changed the editor's. It is the other way round in a plugin
        app->scale = app->processor->scale;
        app->editor->setSize (PLUG_WIDTH, PLUG_HEIGHT);
        app->editor->getPeer()->updateBounds();
    }

    reportSize();
}

//==============================================================================
/** Tells the editor of a change that isn't the user's. */
void showLoaded()
{
    app->processor->dispatchPendingMessages();
    app->loads.loaded = false;
    app->presetName = app->processor->presetName;
}

void receiveFrame (juce::uint8 type, const juce::uint8* payload, size_t size)
{
    auto& p = *app->processor;

    if (type == kPreset)
    {
        // One that was saved here meanwhile is newer
        if (juce::String name, contents; UserPresets::read (payload, size, name, contents) && app->presets.count (name) == 0)
        {
            const auto file = juce::File (p.presetmgr->dir).getChildFile (name);
            if (! file.existsAsFile() && file.replaceWithText (contents))
                app->presets[name] = contents;
        }
    }
    else if (type == kView && ! app->viewReceived)
    {
        ViewState view {};
        app->viewReceived = read (payload, size, view);

        // It may come late, when the host starts the module. What the user has chosen until then stays
        if (app->viewReceived && app->view == ViewState::of (p))
        {
            view.applyTo (p);
            app->view = ViewState::of (p);
            if (app->editor != nullptr)
            {
                juce::Desktop::getInstance().setGlobalScaleFactor (p.scale);
                p.sendChangeMessage();
                showLoaded();
            }
        }
    }
    else if (type == kStatus)
    {
        app->statusReceived |= read (payload, size, app->status);
    }
    else if (type == kSpectrum)
    {
        for (; size >= sizeof (float); payload += sizeof (float), size -= sizeof (float))
        {
            std::memcpy (&p.eqFFTBuffer[p.eqFFTWriteIndex], payload, sizeof (float));
            p.eqFFTWriteIndex = (p.eqFFTWriteIndex + 1) % p.eqFFTBuffer.size();
        }
        p.eqFFTReady = true;
    }
}

void followModule()
{
    auto& p = *app->processor;
    const auto& s = app->status;

    if (app->statusReceived)
    {
        if (s.sampleRate != p.srate)
        {
            p.prepareToPlay (s.sampleRate, 512);
            showLoaded();
            for (const auto* id : { "inputeq_band1_freq", "decayeq_band1_freq" }) // draws the curves again
                if (auto* parameter = p.params.getParameter (id))
                    parameter->sendValueChangedMessageToListeners (parameter->getValue());
        }

        if (s.secondsPerBeat != p.secondsPerBeat)
        {
            p.secondsPerBeat = s.secondsPerBeat;
            if (app->editor != nullptr)
                app->editor->repaint(); // the taps
        }

        p.rmsLeft = s.left;
        p.rmsRight = s.right;
        p.duckEnv = s.ducking;
    }

    // The original does these when it plays. The menus show what the first one sets, and a delay time that is switched from the
    // tempo to seconds starts with what the second one stores.
    p.onSlider();
    p.delay->getTimeSamples();
}

void sendEdits (double timeMs)
{
    auto& p = *app->processor;
    p.dispatchPendingMessages();

    // A preset goes out as a whole: from single parameters the module's linked delay times would make others
    const auto loaded = std::exchange (app->loads.loaded, false);
    if (loaded)
        app->bridge->assumeRemoteHasCurrentValues();

    if (loaded || app->presetName != p.presetName)
    {
        app->presetName = p.presetName;
        p.updateHostDisplay (juce::AudioProcessor::ChangeDetails().withNonParameterStateChanged (true));
    }

    // The editor writes saved and imported ones into the folder
    if (timeMs - app->lastScan > 300.0)
    {
        app->lastScan = timeMs;
        for (const auto& [name, contents] : UserPresets (p).list())
        {
            if (const auto known = app->presets.find (name); known != app->presets.end() && known->second == contents)
                continue;
            app->presets[name] = contents;
            const auto preset = UserPresets::write (name, contents);
            app->bridge->sendPluginFrame (kPreset, preset.getData(), preset.getSize());
        }
    }

    if (const auto view = ViewState::of (p); view != app->view)
    {
        app->view = view;
        app->bridge->sendPluginFrame (kView, &view, sizeof (view));
    }
}
} // namespace

extern "C"
{
EMSCRIPTEN_KEEPALIVE void wclap_ui_set_screen (int width, int height)
{
    juce::webclap::setScreenSize (width, height);
}

EMSCRIPTEN_KEEPALIVE int wclap_ui_init (double pixelRatio)
{
    if (app != nullptr)
        return 1;

    app = new App();
    app->pixelRatio = pixelRatio;

    juce::webclap::registerFont (WebFonts::DejaVuSans_ttf, (size_t) WebFonts::DejaVuSans_ttfSize, true);
    juce::webclap::registerFont (WebFonts::DejaVuSansBold_ttf, (size_t) WebFonts::DejaVuSansBold_ttfSize);
    juce::webclap::setDesktop (16, 16, pixelRatio);

    app->juce = std::make_unique<juce::ScopedJuceInitialiser_GUI>();
    app->processor = std::make_unique<QDelayAudioProcessor>();
    app->processor->prepareToPlay (48000.0, 512);
    app->processor->addChangeListener (&app->loads);
    app->view = ViewState::of (*app->processor);
    showLoaded();
    app->bridge = std::make_unique<juce::webclap::ProcessorBridge> (*app->processor, sendToHost);
    app->bridge->onRemoteState = showLoaded;
    app->bridge->onPluginFrame = receiveFrame;
    app->bridge->sendHello();
    return 1;
}

/** Returns the number of dirty rectangles to copy to the canvas. */
EMSCRIPTEN_KEEPALIVE int wclap_ui_frame (double timeMs)
{
    if (app == nullptr)
        return 0;

    if (app->startTime < 0)
        app->startTime = timeMs;

    followModule();

    // Without an answer from the module after a second, it shows the defaults
    if (app->editor == nullptr && ((app->bridge->getSnapshotsReceived() > 0 && app->viewReceived) || timeMs - app->startTime > 1000.0))
        createEditor();

    const auto changed = juce::webclap::tick (timeMs);

    if (app->editor != nullptr)
    {
        followSize();
        sendEdits (timeMs);
    }

    app->bridge->flush();
    return changed ? (int) juce::webclap::getDirtyRects().size() : 0;
}

EMSCRIPTEN_KEEPALIVE void wclap_ui_set_desktop (int width, int height, double pixelRatio)
{
    if (app != nullptr)
        app->pixelRatio = pixelRatio;

    juce::webclap::setDesktop (width, height, pixelRatio);
}

EMSCRIPTEN_KEEPALIVE const uint8_t* wclap_ui_framebuffer() { return juce::webclap::getFramebuffer(); }
EMSCRIPTEN_KEEPALIVE int wclap_ui_framebuffer_width()      { return juce::webclap::getFramebufferWidth(); }
EMSCRIPTEN_KEEPALIVE int wclap_ui_framebuffer_height()     { return juce::webclap::getFramebufferHeight(); }

/** x, y, width, height per rectangle, physical pixels. */
EMSCRIPTEN_KEEPALIVE const int* wclap_ui_dirty_rects()
{
    return reinterpret_cast<const int*> (juce::webclap::getDirtyRects().data());
}

EMSCRIPTEN_KEEPALIVE void wclap_ui_mouse (int type, float x, float y, int buttons, int modifiers)
{
    juce::webclap::mouse ((juce::webclap::MouseEventType) type, x, y, buttons, modifiers);
}

EMSCRIPTEN_KEEPALIVE int wclap_ui_wheel (float x, float y, float deltaX, float deltaY, int isSmooth, int modifiers)
{
    return juce::webclap::wheel (x, y, deltaX, deltaY, isSmooth != 0, modifiers) ? 1 : 0;
}

EMSCRIPTEN_KEEPALIVE int wclap_ui_key (int isDown, int keyCode, int textCharacter, int modifiers)
{
    return juce::webclap::key (isDown != 0, keyCode, (juce::juce_wchar) textCharacter, modifiers) ? 1 : 0;
}

EMSCRIPTEN_KEEPALIVE void wclap_ui_focus (int hasFocus) { juce::webclap::focus (hasFocus != 0); }

EMSCRIPTEN_KEEPALIVE void wclap_ui_clipboard (const char* utf8)
{
    juce::webclap::setClipboardText (juce::String::fromUTF8 (utf8));
}

/** A protocol frame from the DSP side (relayed by the host). */
EMSCRIPTEN_KEEPALIVE void wclap_ui_receive (const uint8_t* data, int size)
{
    if (app == nullptr)
        return;

    app->bridge->receive (data, (size_t) size);
}

/** Parameter list as JSON, for test hosts that have no DSP module to ask. Not part of the protocol. */
EMSCRIPTEN_KEEPALIVE const char* wclap_ui_describe()
{
    static std::string json;

    if (app == nullptr)
        return "[]";

    juce::Array<juce::var> list;

    for (auto* parameter : app->processor->getParameters())
    {
        auto* object = new juce::DynamicObject();
        object->setProperty ("id", (juce::int64) juce::webclap::ProcessorBridge::clapIdFor (*parameter));
        object->setProperty ("name", parameter->getName (64));
        object->setProperty ("value", parameter->getValue());
        object->setProperty ("text", parameter->getCurrentValueAsText());
        list.add (juce::var (object));
    }

    json = juce::JSON::toString (juce::var (list), true).toStdString();
    return json.c_str();
}

/** Display text for a normalised value, for the same test hosts. */
EMSCRIPTEN_KEEPALIVE const char* wclap_ui_value_text (uint32_t clapId, double value)
{
    static std::string text;

    if (app == nullptr)
        return "";

    if (auto* parameter = app->bridge->findParameter (clapId))
        text = parameter->getText ((float) value, 32).toStdString();
    else
        text.clear();

    return text.c_str();
}
}
