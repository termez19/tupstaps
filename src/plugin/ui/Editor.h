// The editor window: the layout of the page (proto/index.html:17-66, 183-227) and a place for every UI component.
// It owns the animation clock and the UiContext, listens to the engine and hands every new snapshot to the
// components through the context. The components are made here once; each one lives in its own files.
//
// The window keeps the aspect 1.6 and scales one logical frame of 1280x800 (Theme.h frame::) into itself. Inside the
// frame, in page px, bottom to top:
//
//   TopBar          x20  y0    1240x44    #top
//   Logo            x20  y9    120x26     over the left end of TopBar
//   the stage       x20  y48   1240x392   #stage; moved as a whole by ctx.setStageShift (the shake). Its layers are
//                                         all 1240x392: StageView, CurveLayer, StepLayer, Playhead, FxLayer; then
//                                         Legend (x0 y0 800x36) and Readout (x620 y0 620x36)
//   IconRow         x20  y452  420x152    the top of the left panel #pL
//   FamilyPanel     x20  y604  420x184    the bottom of #pL
//   PanelHost       x454 y452  420x336    #pM with the six panel bodies
//   MixPanel        x888 y452  372x336    #pR
//   the tip layer   the whole frame, no mouse (ctx.tipLayer())
//   HelpOverlay, ExportPopover, DropOverlay   the whole frame; shown by ctx.ui().helpOpen, .exportOpen, a file drag
//
// The hairline boxes of the stage and of the three panels (.box, 1 px outside the box) are drawn here.
//
// Keys: keyPressed() asks HelpOverlay, ExportPopover, TopBar, IconRow, then the rest, until one takes the key.
// Escape goes to all of them. In the Standalone window the editor also hears the keys the window itself gets: with
// nothing focused (after a drag of the title bar, a click on the frame) space still plays. In a host it does not: the
// keys of the host's window are the host's (its space starts its transport).
#pragma once

#include <memory>
#include <vector>

#include <juce_audio_processors/juce_audio_processors.h>

#include "plugin/PluginProcessor.h"
#include "plugin/ui/Animator.h"
#include "plugin/ui/UiContext.h"

namespace tt::plugin::ui
{

class CurveLayer;
class DropOverlay;
class ExportPopover;
class FamilyPanel;
class FxLayer;
class HelpOverlay;
class IconRow;
class Legend;
class Logo;
class MixPanel;
class PanelHost;
class Playhead;
class Readout;
class StageView;
class StepLayer;
class TopBar;

class Editor final : public juce::AudioProcessorEditor,
                     public juce::FileDragAndDropTarget,
                     private EngineApi::Listener,
                     private juce::Timer
{
public:
    static constexpr int kMinW = 960, kMinH = 600, kMaxW = 2560, kMaxH = 1600;
    static constexpr int kDefaultW = 1120, kDefaultH = 700;
    static constexpr int kPlayPollMs = 50;

    // The engine of the processor.
    explicit Editor (Processor&);
    // Another engine (tests and the UI tool give an Inline one). It must outlive the editor.
    Editor (Processor&, EngineApi& engine);
    ~Editor() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;
    void parentHierarchyChanged() override;

    // The keys of the whole Standalone window come here (set by the constructor for a Standalone processor; tests).
    void setHearsWindowKeys (bool on);
    juce::Component* keyWindow() const noexcept { return keyWindow_.getComponent(); }
    juce::KeyListener& windowKeys() noexcept { return windowKeys_; }

    // A file dragged from outside: the window is the target, DropOverlay shows it and takes the drop.
    bool isInterestedInFileDrag (const juce::StringArray&) override;
    void fileDragEnter (const juce::StringArray&, int, int) override;
    void fileDragMove (const juce::StringArray&, int, int) override;
    void fileDragExit (const juce::StringArray&) override;
    void filesDropped (const juce::StringArray&, int, int) override;

    // Logical page px -> window px.
    float scale() const noexcept { return scale_; }
    Animator& animator() noexcept { return anim_; }
    UiContext& context() noexcept { return ctx_; }

    // The components (tests and UI states).
    juce::Component& frame() noexcept { return frame_; }
    juce::Component& stageBox() noexcept { return stage_; }   // 1 px bigger than the stage on every side (the outline)
    TopBar& topBar() noexcept { return *topBar_; }
    Logo& logo() noexcept { return *logo_; }
    StageView& stageView() noexcept { return *stageView_; }
    CurveLayer& curveLayer() noexcept { return *curveLayer_; }
    StepLayer& stepLayer() noexcept { return *stepLayer_; }
    Playhead& playhead() noexcept { return *playhead_; }
    FxLayer& fxLayer() noexcept { return *fxLayer_; }
    Legend& legend() noexcept { return *legend_; }
    Readout& readout() noexcept { return *readout_; }
    IconRow& iconRow() noexcept { return *iconRow_; }
    FamilyPanel& familyPanel() noexcept { return *family_; }
    PanelHost& panelHost() noexcept { return *panelHost_; }
    MixPanel& mixPanel() noexcept { return *mix_; }
    HelpOverlay& helpOverlay() noexcept { return *help_; }
    ExportPopover& exportPopover() noexcept { return *export_; }
    DropOverlay& dropOverlay() noexcept { return *drop_; }

private:
    // The logical frame: paints the boxes of the panels.
    struct Frame final : juce::Component
    {
        void paint (juce::Graphics&) override;
    };
    // The stage with its outline.
    struct StageBox final : juce::Component
    {
        void paint (juce::Graphics&) override;
    };

    void engineChanged() override;
    void timerCallback() override;
    void showOverlays();

    EngineApi& engine_;
    Animator anim_;
    UiContext ctx_;
    float scale_ = 1.0f;

    Frame frame_;
    StageBox stage_;
    juce::Component tips_;

    std::unique_ptr<TopBar> topBar_;
    std::unique_ptr<Logo> logo_;
    std::unique_ptr<StageView> stageView_;
    std::unique_ptr<CurveLayer> curveLayer_;
    std::unique_ptr<StepLayer> stepLayer_;
    std::unique_ptr<Playhead> playhead_;
    std::unique_ptr<FxLayer> fxLayer_;
    std::unique_ptr<Legend> legend_;
    std::unique_ptr<Readout> readout_;
    std::unique_ptr<IconRow> iconRow_;
    std::unique_ptr<FamilyPanel> family_;
    std::unique_ptr<PanelHost> panelHost_;
    std::unique_ptr<MixPanel> mix_;
    std::unique_ptr<HelpOverlay> help_;
    std::unique_ptr<ExportPopover> export_;
    std::unique_ptr<DropOverlay> drop_;

    std::vector<UiPart*> keyOrder_;

    // The Standalone window's own keys: what reaches the window and not the editor goes to keyPressed().
    struct WindowKeys final : juce::KeyListener
    {
        explicit WindowKeys (Editor& e) : editor (e) {}
        bool keyPressed (const juce::KeyPress&, juce::Component* origin) override;
        Editor& editor;
    };
    WindowKeys windowKeys_ { *this };
    bool hearsWindowKeys_ = false;
    juce::Component::SafePointer<juce::Component> keyWindow_;   // the window the listener is on
    void attachWindowKeys();
    Connections subs_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Editor)
};

} // namespace tt::plugin::ui
