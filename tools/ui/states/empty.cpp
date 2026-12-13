// The empty frame: the editor as it opens (black, the caption).
#include "tools/ui/UiStates.h"

namespace
{
void setupEmpty (tt::ui_tool::StateEnv& env)
{
    env.editor.animator().tickForTest (16.0);
}
}

TT_UI_STATE (empty, setupEmpty);
