#pragma once
// JUCE side of the Visage renderer (P3): hosts the Visage child window inside the editor, binds the
// v3 shell to the EditorModel through ControlModelBinding, feeds it processor telemetry, owns the
// preset library, and places the native Win32 EDIT for typed values. Built with MS_ENABLE_VISAGE.
#include "ControlModelBinding.h"
#include "NativeValueEditor.h"
#include "PresetLibrary.h"
#include "ui/model/EditorModel.h"
#include "visage_shell/VisageView.h"

#include <juce_gui_extra/juce_gui_extra.h>

#include <map>

class DualResonatorProcessor;

class VisageHostComponent final : public juce::Component
{
public:
    struct Bridge
    {
        std::function<void(ms::ui::Command)> onCommand;   // Load/Save/Clear/Settings/page switches (editor)
        std::function<void(int)> onSelectString;          // EditorModel navigation through the editor
        std::function<int()> skin;
        std::function<int()> uiScalePercent;
    };

    VisageHostComponent(DualResonatorProcessor&, ms::model::EditorModel&, Bridge);
    ~VisageHostComponent() override;

    // The GPU window only exists while rendering is requested AND the component has a peer and
    // is showing, so headless tests never create a D3D device.
    void setRenderingRequested(bool);
    bool isRenderingRequested() const noexcept { return requested_; }
    bool isRendering() const noexcept;
    bool lastAttachFailed() const noexcept { return attachFailed_; }

    void refresh();                                 // message thread, editor timer (15 Hz)
    void presetFileLoaded(const juce::File&);       // after a Load/Save through the file chooser
    void* visageNativeHandle() const noexcept;
    bool saveVisageScreenshot(const juce::File& destination);
    NativeValueEditor& valueEditor() noexcept { return edit_; }
    const PresetLibrary& presets() const noexcept { return library_; }
    bool stepPreset(int delta);
    bool selectPreset(int index);

    void resized() override;
    void parentHierarchyChanged() override;
    void visibilityChanged() override;
    void hostWindowResized(int physicalWidth, int physicalHeight);   // WM_SIZE of the host HWND

private:
    void updateAttachment();
    void fitHostToPeer();
    void attach();
    void detach();
    void rescanPresets();
    void handleCommand(ms::ui::Command);
    void beginTextEdit(ms::model::ControlModel&, ms::ui::kit::DesignRect);

    DualResonatorProcessor& processor_;
    ms::model::EditorModel& model_;
    Bridge bridge_;
    std::vector<std::unique_ptr<ControlModelBinding>> bindings_;   // [0..4] = the five globals
    std::map<std::string, ControlModelBinding*> bindingById_;
    PresetLibrary library_;
    int presetIndex_ = -1;
    juce::String presetName_ = "Init";
    std::vector<ms::ui::PresetItem> presetItems_;
    void* hostWindow_ = nullptr;
    void* hostPeer_ = nullptr;
    juce::Rectangle<int> nativeBounds_;
    std::unique_ptr<ms::ui::VisageView> view_;
    NativeValueEditor edit_;
    ms::ui::Page editingPage_ = ms::ui::Page::Resochord;
    ms::model::ControlModel* editing_ = nullptr;
    std::string statusTitle_, statusText_;
    std::vector<float> scope_;
    bool requested_ = false, attachFailed_ = false, attaching_ = false;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(VisageHostComponent)
};
