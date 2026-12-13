// The states of the icons and of the source panel: an icon in the middle of a drag (the value tip under it), the kit open and another
// icon under the mouse, the source panel with a slice under the mouse. The mouse events go straight into the components.
#include "tools/ui/UiStates.h"

#include "plugin/ui/IconRow.h"
#include "plugin/ui/PanelHost.h"
#include "plugin/ui/PanelSource.h"
#include "plugin/ui/UiContext.h"

namespace
{
using namespace tt::plugin::ui;

juce::MouseEvent mouseAt (juce::Component& c, juce::Point<float> p, juce::Point<float> downPos, bool dragged)
{
    const juce::Time t = juce::Time::getCurrentTime();
    return juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(), p,
                             juce::ModifierKeys (juce::ModifierKeys::leftButtonModifier), 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, &c, &c, t,
                             downPos, t, 1, dragged);
}

void settle (tt::ui_tool::StateEnv& env)
{
    for (int i = 0; i < 12; ++i)
        env.editor.animator().tickForTest (16.0);
}

// The feel icon pulled to the right by 60 px: its level is longer and the tip says the swing. The mouse stays down.
void setupIconDrag (tt::ui_tool::StateEnv& env)
{
    env.editor.context().setPanel (PanelId::groove);
    settle (env);
    IconRow& row = env.editor.iconRow();
    const auto start = IconRow::cellRect (3).getCentre();
    row.mouseMove (mouseAt (row, start, start, false));
    row.mouseDown (mouseAt (row, start, start, false));
    row.mouseDrag (mouseAt (row, start + juce::Point<float> (60.0f, -12.0f), start, true));
    settle (env);
}

// The kit panel open (its icon lit with the glow) and the pointer over the sound icon.
void setupIconHover (tt::ui_tool::StateEnv& env)
{
    env.editor.context().setPanel (PanelId::kit);
    settle (env);
    IconRow& row = env.editor.iconRow();
    const auto at = IconRow::cellRect (4).getCentre();
    row.mouseMove (mouseAt (row, at, at, false));
}

// The source panel with the pointer over the third hit of the wave.
void setupSourceHover (tt::ui_tool::StateEnv& env)
{
    env.editor.context().setPanel (PanelId::source);
    settle (env);
    auto& panel = static_cast<PanelSource&> (env.editor.panelHost().panel (PanelId::source));
    int found = 0;
    for (int c = 0; c < PanelSource::kW; ++c)
    {
        const int i = panel.sliceAt (static_cast<float> (c) + 2.0f);
        if (i >= 2)
        {
            found = c;
            break;
        }
    }
    const juce::Point<float> p (static_cast<float> (found) + 2.0f, static_cast<float> (panel.waveRect().getCentreY()));
    panel.mouseMove (mouseAt (panel, p, p, false));
    settle (env);
}

const tt::ui_tool::Registrar kStates[] = {
    { "icon-drag", setupIconDrag },
    { "icon-hover", setupIconHover },
    { "source-hover-slice", setupSourceHover },
};
} // namespace
