#include "PluginEditor.h"

#include "Parameters.h"

#if LOGAN_WEB_UI
    #include <LoganUiData.h>
#endif

namespace
{
// The page is the instrument photo (2048 x 759) at full width plus a bar of 4.8 % of the width.
constexpr int kDefaultWidth = 1200;
constexpr double kAspect = 1.0 / (759.0 / 2048.0 + 0.048);
} // namespace

StringTheoryEditor::StringTheoryEditor (StringTheoryProcessor& p)
    : AudioProcessorEditor (p),
      processor (p)
{
#if LOGAN_WEB_UI
    for (auto* param : p.getParameters())
        if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (param))
            params.push_back (ranged);
    sentValues.assign (params.size(), -1.0f);

    if (auto options = webOptions(); juce::WebBrowserComponent::areOptionsSupported (options))
    {
        web = std::make_unique<juce::WebBrowserComponent> (options);
        addAndMakeVisible (*web);
        web->goToURL (juce::WebBrowserComponent::getResourceProviderRoot());
        setResizable (true, true);
        getConstrainer()->setFixedAspectRatio (kAspect);
        setResizeLimits (800, juce::roundToInt (800 / kAspect), 2400, juce::roundToInt (2400 / kAspect));
        setSize (kDefaultWidth, juce::roundToInt (kDefaultWidth / kAspect));
        startTimerHz (30);
        return;
    }
#endif
    buildFallbackEditor();
}

StringTheoryEditor::~StringTheoryEditor()
{
    stopTimer();
#if LOGAN_WEB_UI
    endAllGestures();
#endif
}

void StringTheoryEditor::buildFallbackEditor()
{
    generic = std::make_unique<juce::GenericAudioProcessorEditor> (processor);
    keyboard = std::make_unique<juce::MidiKeyboardComponent> (processor.getKeyboardState(), juce::MidiKeyboardComponent::horizontalKeyboard);
    keyboard->setAvailableRange (logan::kDefaultLowestNote, logan::kDefaultLowestNote + logan::kNumKeys - 1);
    for (int i = 0; i < processor.getNumPrograms(); ++i)
        presets.addItem (processor.getProgramName (i), i + 1);
    presets.setSelectedId (processor.getCurrentProgram() + 1, juce::dontSendNotification);
    presets.onChange = [this] { processor.setCurrentProgram (presets.getSelectedId() - 1); };
    addAndMakeVisible (presets);
    addAndMakeVisible (*generic);
    addAndMakeVisible (*keyboard);
    setSize (720, 350);
}

void StringTheoryEditor::resized()
{
    auto area = getLocalBounds();
#if LOGAN_WEB_UI
    if (web != nullptr)
    {
        web->setBounds (area);
        return;
    }
#endif
    keyboard->setBounds (area.removeFromBottom (90));
    presets.setBounds (area.removeFromTop (28).reduced (4, 2).withWidth (200));
    generic->setBounds (area);
}

void StringTheoryEditor::timerCallback()
{
#if LOGAN_WEB_UI
    if (web == nullptr || ! pageReady)
        return;

    juce::Array<juce::var> changed;
    for (size_t i = 0; i < params.size(); ++i)
    {
        const float v = params[i]->getValue();
        if (std::abs (v - sentValues[i]) < 1.0e-6f)
            continue;
        sentValues[i] = v;
        auto* o = new juce::DynamicObject();
        o->setProperty ("id", params[i]->getParameterID());
        o->setProperty ("value", v);
        o->setProperty ("text", params[i]->getText (v, 32) + (params[i]->getLabel().isEmpty() ? "" : " " + params[i]->getLabel()));
        changed.add (juce::var (o));
    }
    if (! changed.isEmpty())
    {
        auto* o = new juce::DynamicObject();
        o->setProperty ("params", changed);
        web->emitEventIfBrowserIsVisible ("loganParams", juce::var (o));
    }

    // Held keys (MIDI from the host, the page's own keys) as key indices of the 49-key keyboard.
    const int lowest = 12 * (juce::roundToInt (processor.getState().getRawParameterValue (logan::param::octave)->load()) + 2);
    std::array<bool, logan::kNumKeys> keys {};
    for (int k = 0; k < logan::kNumKeys; ++k)
        keys[(size_t) k] = processor.getKeyboardState().isNoteOnForChannels (0xffff, lowest + k);
    if (keys != sentKeys || lowest != sentLowestNote)
    {
        sentKeys = keys;
        sentLowestNote = lowest;
        juce::Array<juce::var> held;
        for (int k = 0; k < logan::kNumKeys; ++k)
            if (keys[(size_t) k])
                held.add (k);
        auto* o = new juce::DynamicObject();
        o->setProperty ("held", held);
        web->emitEventIfBrowserIsVisible ("loganKeys", juce::var (o));
    }
#endif
}

#if LOGAN_WEB_UI
juce::WebBrowserComponent::Options StringTheoryEditor::webOptions()
{
    using Options = juce::WebBrowserComponent::Options;
    auto options = Options {}
        .withNativeIntegrationEnabled()
        .withKeepPageLoadedWhenBrowserIsHidden()
        .withResourceProvider ([] (const juce::String& url) { return resource (url); })
        .withNativeFunction ("loganHello", [this] (const juce::Array<juce::var>&, auto complete)
        {
            pageReady = true;
            sentKeys = {};
            sentLowestNote = -1;
            complete (helloPayload());
        })
        .withNativeFunction ("loganSet", [this] (const juce::Array<juce::var>& args, auto complete)
        {
            if (args.size() >= 2)
                if (auto* p = parameter (args[0].toString()))
                {
                    const bool inGesture = std::find (gestures.begin(), gestures.end(), p) != gestures.end();
                    if (! inGesture)
                        p->beginChangeGesture();
                    p->setValueNotifyingHost (juce::jlimit (0.0f, 1.0f, (float) (double) args[1]));
                    if (! inGesture)
                        p->endChangeGesture();
                }
            complete ({});
        })
        .withNativeFunction ("loganGesture", [this] (const juce::Array<juce::var>& args, auto complete)
        {
            if (args.size() >= 2)
                if (auto* p = parameter (args[0].toString()))
                {
                    const auto it = std::find (gestures.begin(), gestures.end(), p);
                    if ((bool) args[1] && it == gestures.end())
                    {
                        p->beginChangeGesture();
                        gestures.push_back (p);
                    }
                    else if (! (bool) args[1] && it != gestures.end())
                    {
                        p->endChangeGesture();
                        gestures.erase (it);
                    }
                }
            complete ({});
        })
        .withNativeFunction ("loganNote", [this] (const juce::Array<juce::var>& args, auto complete)
        {
            if (args.size() >= 2)
            {
                const int key = (int) args[0];
                const int lowest = 12 * (juce::roundToInt (processor.getState().getRawParameterValue (logan::param::octave)->load()) + 2);
                if (key >= 0 && key < logan::kNumKeys)
                {
                    if ((bool) args[1])
                        processor.getKeyboardState().noteOn (1, lowest + key, 0.8f);
                    else
                        processor.getKeyboardState().noteOff (1, lowest + key, 0.0f);
                }
            }
            complete ({});
        });
   #if JUCE_WINDOWS
    options = options.withBackend (Options::Backend::webview2)
                  .withWinWebView2Options (Options::WinWebView2 {}
                                               .withUserDataFolder (juce::File::getSpecialLocation (juce::File::tempDirectory)
                                                                        .getChildFile ("StringTheory2-WebView2"))
                                               .withBackgroundColour (juce::Colours::black));
   #endif
    return options;
}

std::optional<juce::WebBrowserComponent::Resource> StringTheoryEditor::resource (const juce::String& url)
{
    // Files are embedded flat and looked up by file name (all names in ui/ are unique).
    auto path = url.upToFirstOccurrenceOf ("?", false, false);
    auto name = path.fromLastOccurrenceOf ("/", false, false);
    if (name.isEmpty())
        name = "index.html";

    for (int i = 0; i < LoganUi::namedResourceListSize; ++i)
    {
        if (name != LoganUi::getNamedResourceOriginalFilename (LoganUi::namedResourceList[i]))
            continue;
        int size = 0;
        const auto* data = LoganUi::getNamedResource (LoganUi::namedResourceList[i], size);
        const auto ext = name.fromLastOccurrenceOf (".", false, false).toLowerCase();
        const juce::String mime = ext == "html" ? "text/html"
                                : ext == "js"   ? "text/javascript"
                                : ext == "css"  ? "text/css"
                                : ext == "png"  ? "image/png"
                                : ext == "svg"  ? "image/svg+xml"
                                : ext == "jpg"  ? "image/jpeg"
                                                : "application/octet-stream";
        const auto* bytes = reinterpret_cast<const std::byte*> (data);
        return juce::WebBrowserComponent::Resource { std::vector<std::byte> (bytes, bytes + size), mime };
    }
    return std::nullopt;
}

juce::var StringTheoryEditor::helloPayload()
{
    juce::Array<juce::var> list;
    for (size_t i = 0; i < params.size(); ++i)
    {
        auto* p = params[i];
        const float v = p->getValue();
        sentValues[i] = v;
        const bool stepped = dynamic_cast<juce::AudioParameterInt*> (p) != nullptr
                          || dynamic_cast<juce::AudioParameterChoice*> (p) != nullptr
                          || dynamic_cast<juce::AudioParameterBool*> (p) != nullptr;
        auto* o = new juce::DynamicObject();
        o->setProperty ("id", p->getParameterID());
        o->setProperty ("name", p->getName (64));
        o->setProperty ("value", v);
        o->setProperty ("default", p->getDefaultValue());
        o->setProperty ("text", p->getText (v, 32) + (p->getLabel().isEmpty() ? "" : " " + p->getLabel()));
        o->setProperty ("steps", stepped ? p->getNumSteps() : 0);
        if (auto* choice = dynamic_cast<juce::AudioParameterChoice*> (p))
        {
            juce::Array<juce::var> names;
            for (const auto& name : choice->choices)
                names.add (name);
            o->setProperty ("choices", names);
        }
        list.add (juce::var (o));
    }
    auto* o = new juce::DynamicObject();
    o->setProperty ("params", list);
    return juce::var (o);
}

juce::RangedAudioParameter* StringTheoryEditor::parameter (const juce::String& id) const
{
    for (auto* p : params)
        if (p->getParameterID() == id)
            return p;
    return nullptr;
}

void StringTheoryEditor::endAllGestures()
{
    for (auto* p : gestures)
        p->endChangeGesture();
    gestures.clear();
}
#endif
