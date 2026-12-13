// The registry of the UI states of tupstaps_ui_tool. A state is one function that brings the editor into a look to
// shoot; `snap` renders every registered state into a PNG. States live in tools/ui/states/<name>.cpp (picked up by the
// glob), each registers itself with TT_UI_STATE (static registration), so main.cpp never changes when a state is added.
//
//   static void setup (tt::ui_tool::StateEnv& env) { env.editor.animator().tickForTest (16.0); }
//   TT_UI_STATE (my_state, setup);
//
// The editor is real (Processor + Editor), 1280x800, the Animator runs on its manual clock. Message thread only.
#pragma once

#include <string>
#include <vector>

#include "plugin/PluginProcessor.h"
#include "plugin/ui/Editor.h"

namespace tt::ui_tool
{

struct StateEnv
{
    tt::plugin::Processor& proc;
    tt::plugin::ui::Editor& editor;
};

using SetupFn = void (*) (StateEnv&);

struct StateEntry
{
    std::string name;
    SetupFn setup;
};

// All registered states (the order of static initialisation is unspecified: the tool sorts them by name).
std::vector<StateEntry>& registry();

struct Registrar
{
    Registrar (const char* name, SetupFn setup) { registry().push_back ({ name, setup }); }
};

} // namespace tt::ui_tool

#define TT_UI_STATE(name, setupFn) static ::tt::ui_tool::Registrar ttUiState_##name (#name, setupFn)
