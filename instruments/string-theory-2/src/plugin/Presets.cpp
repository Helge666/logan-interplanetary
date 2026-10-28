#include "Presets.h"

#include "Parameters.h"

namespace logan::presets
{
void apply (juce::AudioProcessorValueTreeState& state, int index)
{
    if (index < 0 || index >= (int) kNames.size())
        return;

    auto setNormalised = [&] (const char* id, float value)
    {
        if (auto* p = state.getParameter (id))
        {
            p->beginChangeGesture();
            p->setValueNotifyingHost (value);
            p->endChangeGesture();
        }
    };
    auto setDefault = [&] (const char* id)
    {
        if (auto* p = state.getParameter (id))
            setNormalised (id, p->getDefaultValue());
    };

    for (size_t sec = 0; sec < 2; ++sec)
    {
        for (const char* id : param::drawbar[sec])
            setDefault (id);
        setDefault (param::attack[sec]);
        setDefault (param::sustain[sec]);
    }
    setDefault (param::bassBass);
    setDefault (param::bassPerc);
    if (auto* mode = state.getParameter (param::mode))
        setNormalised (param::mode, mode->convertTo0to1 ((float) index));
}
} // namespace logan::presets
