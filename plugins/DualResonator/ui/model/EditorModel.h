#pragma once
// Framework-neutral editor model: owns every ControlModel, the page/section/string navigation and
// the visibility/enable/layout rules that used to live in DualResonatorEditor::EnginePage.
// Pure functions of the APVTS values plus navigation state; safe to use with no window or GPU.
#include "ControlModel.h"
#include "../EditorPage.h"

#include <array>
#include <map>
#include <memory>

namespace ms::model
{
class EditorModel
{
public:
    static constexpr const char* kEditorPage = "editor";      // global controls, editor coordinates
    static constexpr const char* kResochordPage = "resoPage";  // page-local coordinates
    static constexpr const char* kModalPage = "modalPage";
    static constexpr int kEditorWidth = 1080, kEditorHeight = 720;
    static constexpr int kPageX = 12, kPageY = 96, kPageWidth = 1056, kPageHeight = 530;

    explicit EditorModel(juce::AudioProcessorValueTreeState&);

    // ---- inventory ----------------------------------------------------------------------
    const std::vector<ControlModel*>& controls() const noexcept { return all_; }
    std::vector<ControlModel*> pageControls(const juce::String& pageId) const;
    ControlModel* find(const juce::String& id) const;
    ControlModel& control(const juce::String& id) const;   // jasserts and throws on unknown id
    // Named groups the renderers need to arrange or label.
    ControlModel& globalControl(int index) const { return *globals_[static_cast<size_t>(index)]; }   // blend mix outputDb limiter bypass
    ControlModel& stringControl(int string, int field) const { return *strings_[static_cast<size_t>(string)][static_cast<size_t>(field)]; }
    enum StringField { On, Freq, Fb, Damp, Level, Detune };

    // ---- navigation (never writes a parameter) -----------------------------------------
    void showEnginePage(bool modal);
    void showMasterPage() noexcept { visagePage_ = ui::Page::Master; }
    ui::Page visagePage() const noexcept { return visagePage_; }
    void showSection(bool modal, int section);    // Resochord has one section; out-of-range is clamped
    void selectString(int string);
    bool showingModal() const noexcept { return showingModal_; }
    int modalSection() const noexcept { return section_; }
    int selectedString() const noexcept { return selectedString_; }
    int modalModel() const noexcept { return modalModel_; }
    bool isModalMidiControl(const juce::String& id) const;
    // The Visage pages share the fallback editor’s model and enable rules.
    bool modalControlAvailable(const juce::String& id) const;
    bool modalControlEnabled(const juce::String& id) const;

    // ---- geometry -------------------------------------------------------------------------
    Bounds pageBounds(const juce::String& pageId) const;   // local bounds of the page itself
    bool isPageShown(const juce::String& pageId) const;
    bool isEffectivelyVisible(const ControlModel& c) const { return c.isVisible() && isPageShown(c.pageId()); }

    // Re-reads the context parameters (pitch mode, link, modal model, filter, exciter, hammer)
    // and re-applies visibility/enable/layout. Returns true if any control state changed.
    // The modal layout only re-runs when one of its four inputs changed, so unrelated host
    // automation never reflows the page (an open numeric edit survives it).
    bool refreshContext();
    int layoutRevision() const noexcept { return revision_; }

private:
    ControlModel* add(const juce::String& page, const juce::String& id, const juce::String& title, Style = Style::Field);
    void layoutGlobal();
    void layoutResochord();
    void layoutModal();
    float raw(const char* id) const;

    juce::AudioProcessorValueTreeState& state_;
    std::vector<std::unique_ptr<ControlModel>> owned_;
    std::vector<ControlModel*> all_;
    std::array<ControlModel*, 5> globals_ {};
    std::vector<ControlModel*> resoPrimary_, resoColors_, modalPrimary_;
    std::array<std::array<ControlModel*, 6>, 6> strings_ {};
    std::map<juce::String, ControlModel*> modal_;
    bool showingModal_ = false;
    ui::Page visagePage_ = ui::Page::Resochord;
    int section_ = 0, selectedString_ = 0;
    int modalModel_ = -1, modalFilter_ = -1;
    bool midiEnabled_ = false, hammerEnabled_ = false;
    int revision_ = 0;
};
}
