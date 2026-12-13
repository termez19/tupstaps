#include "plugin/ui/Editor.h"

#include <algorithm>

#include "plugin/ui/CurveLayer.h"
#include "plugin/ui/DropOverlay.h"
#include "plugin/ui/ExportPopover.h"
#include "plugin/ui/FamilyPanel.h"
#include "plugin/ui/FxLayer.h"
#include "plugin/ui/HelpOverlay.h"
#include "plugin/ui/IconRow.h"
#include "plugin/ui/Legend.h"
#include "plugin/ui/Logo.h"
#include "plugin/ui/MixPanel.h"
#include "plugin/ui/PanelHost.h"
#include "plugin/ui/Playhead.h"
#include "plugin/ui/Readout.h"
#include "plugin/ui/StageGeom.h"
#include "plugin/ui/StageView.h"
#include "plugin/ui/StepLayer.h"
#include "plugin/ui/Theme.h"
#include "plugin/ui/TopBar.h"

namespace tt::plugin::ui
{

namespace
{
// The page (index.html:22, 43, 63-66).
const juce::Rectangle<int> kTop { 20, 0, 1240, 44 };
const juce::Rectangle<int> kLogo { 20, 9, 120, 26 };
const juce::Rectangle<int> kStage { 20, 48, 1240, 392 };
const juce::Rectangle<int> kLeft { 20, 452, 420, 336 };
const juce::Rectangle<int> kMiddle { 454, 452, 420, 336 };
const juce::Rectangle<int> kRight { 888, 452, 372, 336 };
constexpr int kIconsH = 152;                                    // the icons take the top of the left panel
const juce::Rectangle<int> kLegend { 0, 0, 800, 36 };       // inside the stage
const juce::Rectangle<int> kReadout { 620, 0, 620, 36 };    // inside the stage

// .box { outline: 1px solid var(--line) }: the line lies outside the box.
void paintBox (juce::Graphics& g, juce::Rectangle<int> box)
{
    g.setColour (grey::line);
    g.drawRect (box.expanded (1), 1);
}
} // namespace

void Editor::Frame::paint (juce::Graphics& g)
{
    paintBox (g, kLeft);
    paintBox (g, kMiddle);
    paintBox (g, kRight);
}

void Editor::StageBox::paint (juce::Graphics& g)
{
    g.setColour (grey::line);
    g.drawRect (getLocalBounds(), 1);
}

Editor::Editor (Processor& p) : Editor (p, p.engine())
{
}

Editor::Editor (Processor& p, EngineApi& engine)
    : juce::AudioProcessorEditor (p), engine_ (engine), anim_ (*this), ctx_ (engine, anim_)
{
    static_assert (stage::SW == 1240 && stage::SH == 392, "kStage is the stage of StageGeom.h");

    setOpaque (true);
    setWantsKeyboardFocus (true);
    hearsWindowKeys_ = p.wrapperType == juce::AudioProcessor::wrapperType_Standalone;

    frame_.setBounds (frame::bounds());
    frame_.setInterceptsMouseClicks (false, true);
    addAndMakeVisible (frame_);

    const auto add = [] (juce::Component& parent, juce::Component& c, juce::Rectangle<int> bounds)
    {
        c.setBounds (bounds);
        parent.addAndMakeVisible (c);
    };

    topBar_ = std::make_unique<TopBar> (ctx_);
    topBar_->setShowsSync (! hearsWindowKeys_);   // the Standalone app has no host to follow
    logo_ = std::make_unique<Logo> (ctx_);
    add (frame_, *topBar_, kTop);
    add (frame_, *logo_, kLogo);

    // The stage: its layers are all of its size and lie 1 px inside the box that draws the outline.
    stage_.setInterceptsMouseClicks (false, true);
    add (frame_, stage_, kStage.expanded (1));
    const juce::Rectangle<int> layer { 1, 1, kStage.getWidth(), kStage.getHeight() };
    stageView_ = std::make_unique<StageView> (ctx_);
    curveLayer_ = std::make_unique<CurveLayer> (ctx_);
    stepLayer_ = std::make_unique<StepLayer> (ctx_);
    playhead_ = std::make_unique<Playhead> (ctx_);
    fxLayer_ = std::make_unique<FxLayer> (ctx_);
    legend_ = std::make_unique<Legend> (ctx_);
    readout_ = std::make_unique<Readout> (ctx_);
    add (stage_, *stageView_, layer);
    add (stage_, *curveLayer_, layer);
    add (stage_, *stepLayer_, layer);
    add (stage_, *playhead_, layer);
    add (stage_, *fxLayer_, layer);
    add (stage_, *legend_, kLegend.translated (1, 1));
    add (stage_, *readout_, kReadout.translated (1, 1));

    iconRow_ = std::make_unique<IconRow> (ctx_);
    family_ = std::make_unique<FamilyPanel> (ctx_);
    panelHost_ = std::make_unique<PanelHost> (ctx_);
    mix_ = std::make_unique<MixPanel> (ctx_);
    add (frame_, *iconRow_, kLeft.withHeight (kIconsH));
    add (frame_, *family_, kLeft.withTrimmedTop (kIconsH));
    add (frame_, *panelHost_, kMiddle);
    add (frame_, *mix_, kRight);

    tips_.setInterceptsMouseClicks (false, false);
    add (frame_, tips_, frame::bounds());
    ctx_.setTipLayer (&tips_);

    help_ = std::make_unique<HelpOverlay> (ctx_);
    export_ = std::make_unique<ExportPopover> (ctx_);
    drop_ = std::make_unique<DropOverlay> (ctx_);
    help_->setBounds (frame::bounds());
    export_->setBounds (frame::bounds());
    drop_->setBounds (frame::bounds());
    frame_.addChildComponent (*help_);
    frame_.addChildComponent (*export_);
    frame_.addChildComponent (*drop_);

    keyOrder_ = { help_.get(), export_.get(), topBar_.get(), iconRow_.get(), panelHost_.get(), curveLayer_.get(),
                  stepLayer_.get(), stageView_.get(), legend_.get(), mix_.get(), family_.get(), logo_.get(),
                  fxLayer_.get(), readout_.get(), playhead_.get(), drop_.get() };

    subs_ += ctx_.onUiChange.connect ([this] (UiChange what)
    {
        if (what == UiChange::help || what == UiChange::exportOpen)
            showOverlays();
    });
    subs_ += ctx_.onStageShift.connect ([this] (juce::Point<float> shift)
    {
        stage_.setTransform (shift.isOrigin() ? juce::AffineTransform() : juce::AffineTransform::translation (shift));
    });
    showOverlays();

    engine_.addListener (this);
    ctx_.setSnapshot (engine_.snapshot());   // what was published between the context and the listener
    startTimer (kPlayPollMs);

    setResizable (true, true);
    setResizeLimits (kMinW, kMinH, kMaxW, kMaxH);
    getConstrainer()->setFixedAspectRatio (static_cast<double> (frame::aspect));
    setSize (kDefaultW, kDefaultH);
}

Editor::~Editor()
{
    if (keyWindow_ != nullptr) keyWindow_->removeKeyListener (&windowKeys_);
    stopTimer();
    engine_.removeListener (this);
    ctx_.endGesture();   // a drag that the closing window cut off must not leave the engine inside a gesture
    subs_.clear();
}

void Editor::showOverlays()
{
    help_->setVisible (ctx_.ui().helpOpen);
    export_->setVisible (ctx_.ui().exportOpen);
}

void Editor::engineChanged()
{
    ctx_.setSnapshot (engine_.snapshot());
}

void Editor::timerCallback()
{
    ctx_.pollPlaying();
}

void Editor::resized()
{
    const float w = static_cast<float> (getWidth()), h = static_cast<float> (getHeight());
    scale_ = std::max (0.01f, std::min (w / static_cast<float> (frame::w), h / static_cast<float> (frame::h)));
    // The logical frame, centred in the window (letterbox if a host forces a size off 16:10).
    const float dx = (w - static_cast<float> (frame::w) * scale_) * 0.5f;
    const float dy = (h - static_cast<float> (frame::h) * scale_) * 0.5f;
    frame_.setTransform (juce::AffineTransform::scale (scale_).translated (dx, dy));
    ctx_.setScale (scale_);
}

void Editor::paint (juce::Graphics& g)
{
    g.fillAll (grey::bg);
}

bool Editor::keyPressed (const juce::KeyPress& key)
{
    // Escape closes the help and the export and takes a stroke back with one press (index.html:1620).
    if (key == juce::KeyPress::escapeKey)
    {
        bool taken = false;
        for (UiPart* part : keyOrder_)
            taken = part->handleKey (key) || taken;
        return taken;
    }
    for (UiPart* part : keyOrder_)
        if (part->handleKey (key))
            return true;
    return false;
}

void Editor::setHearsWindowKeys (bool on)
{
    hearsWindowKeys_ = on;
    attachWindowKeys();
}

void Editor::parentHierarchyChanged()
{
    juce::AudioProcessorEditor::parentHierarchyChanged();
    attachWindowKeys();
}

void Editor::attachWindowKeys()
{
    juce::Component* const window = hearsWindowKeys_ ? getTopLevelComponent() : nullptr;
    juce::Component* const target = window == this ? nullptr : window;
    if (target == keyWindow_.getComponent()) return;
    if (keyWindow_ != nullptr) keyWindow_->removeKeyListener (&windowKeys_);
    keyWindow_ = target;
    if (target != nullptr) target->addKeyListener (&windowKeys_);
}

// A key from inside the editor came through keyPressed() already (and was not taken): not twice.
bool Editor::WindowKeys::keyPressed (const juce::KeyPress& key, juce::Component* origin)
{
    if (origin == &editor || editor.isParentOf (origin)) return false;
    if (auto* focused = juce::Component::getCurrentlyFocusedComponent())
        if (focused == &editor || editor.isParentOf (focused)) return false;
    return editor.keyPressed (key);
}

bool Editor::isInterestedInFileDrag (const juce::StringArray& files)
{
    return ! files.isEmpty();   // everything: a wrong file gets a message instead of a silent no
}

void Editor::fileDragEnter (const juce::StringArray&, int, int)
{
    drop_->dragEnter();
}

void Editor::fileDragMove (const juce::StringArray&, int, int)
{
    drop_->dragEnter();
}

void Editor::fileDragExit (const juce::StringArray&)
{
    drop_->dragExit();
}

void Editor::filesDropped (const juce::StringArray& paths, int, int)
{
    drop_->dropped (paths);
}

} // namespace tt::plugin::ui
