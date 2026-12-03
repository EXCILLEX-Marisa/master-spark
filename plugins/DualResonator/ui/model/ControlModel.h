#pragma once
// Framework-neutral model of one parameter control (P1 of docs/ui-redesign/visage-migration-plan.md).
// Holds everything the UI contract cares about — value text, typed entry, gestures, tooltip,
// contextual choice items, and the layout state written by EditorModel — without any JUCE GUI
// or Visage dependency. JUCE ParameterControl (today) and the Visage widgets (P2+) only render it.
#include <juce_audio_processors/juce_audio_processors.h>

#include <vector>

namespace ms::model
{
// Integer rectangle in the coordinate space of the owning page (see EditorModel::pageBounds).
struct Bounds
{
    int x = 0, y = 0, w = 0, h = 0;
    int right() const noexcept { return x + w; }
    int bottom() const noexcept { return y + h; }
    bool isEmpty() const noexcept { return w <= 0 || h <= 0; }
    bool contains(const Bounds& o) const noexcept
    {
        return o.x >= x && o.y >= y && o.right() <= right() && o.bottom() <= bottom();
    }
    bool intersects(const Bounds& o) const noexcept
    {
        return !isEmpty() && !o.isEmpty() && o.x < right() && x < o.right() && o.y < bottom() && y < o.bottom();
    }
    bool operator==(const Bounds& o) const noexcept { return x == o.x && y == o.y && w == o.w && h == o.h; }
    bool operator!=(const Bounds& o) const noexcept { return !(*this == o); }
};

// Presentation role. Renderers map it to a widget: Macro = knob, Fader = vertical fader,
// Blend = cross-fader, Field/Channel/Frequency = horizontal value strips.
enum class Style { Field, Channel, Frequency, Macro, Blend, Fader };
enum class Kind { Continuous, Choice, Toggle };

struct ChoiceItem
{
    int id = 0;   // 1-based for plain choices; 100 + table index for Resochord chord voicings
    juce::String text;
};

class ControlModel
{
public:
    ControlModel(juce::AudioProcessorValueTreeState&, juce::String id, juce::String title, Style, juce::String pageId);

    const juce::String& parameterId() const noexcept { return id_; }
    const juce::String& title() const noexcept { return title_; }
    const juce::String& pageId() const noexcept { return pageId_; }
    juce::String parameterName() const { return parameter_.getName(128); }
    Kind kind() const noexcept { return kind_; }
    Style style() const noexcept { return style_; }
    bool isModal() const { return id_.startsWith("modal_"); }
    juce::RangedAudioParameter& parameter() const noexcept { return parameter_; }

    // ---- values -------------------------------------------------------------------------
    double value() const;                 // physical (denormalised) value
    float normalised() const;
    bool usesModelRail() const { return id_ == "reso_modelPosition"; }
    juce::String displayText() const;     // the readout text, e.g. "-7.2 dB", "Membrane / Bell 0.37"
    double doubleClickDefault() const;    // physical default value restored by double-click
    juce::String tooltip() const;         // functional help; never a bare range
    juce::String readoutTooltip() const;  // tooltip plus editing hints

    // ---- gestures (one Begin/End pair per drag or committed edit) ----------------------
    void beginGesture();
    void setNormalised(float);
    void endGesture();
    void restoreDefault();                // right-click "Restore default" (chord voicing in Chord mode)

    // ---- typed entry ---------------------------------------------------------------------
    // Accepts a number with an optional unit matching the parameter (%, Hz/kHz, dB, ct, s).
    // Invalid or out-of-range text changes nothing, sends no gesture and sets hasInputError().
    bool commitText(const juce::String&);
    bool hasInputError() const noexcept { return inputError_; }
    void clearInputError() noexcept { inputError_ = false; }
    bool acceptsText() const noexcept { return kind_ == Kind::Continuous && enabled_; }

    // ---- choices -------------------------------------------------------------------------
    bool usesContextualChoice() const { return id_ == "reso_scType" || id_ == "modal_exciter"; }
    std::vector<ChoiceItem> choiceItems() const;
    int selectedChoiceId() const;          // 0 = nothing selected (legacy custom chord)
    juce::String selectedChoiceText() const;
    juce::String choicePlaceholder() const;
    void selectChoice(int itemId);         // writes the parameter(s) with a gesture pair
    // Re-evaluates context-dependent items (reso_scType switches between scales and chord
    // voicings with Pitch mode). Returns true when the item list or title changed.
    bool refreshChoice();
    int choiceRevision() const noexcept { return choiceRevision_; }

    // ---- layout state, written by EditorModel ------------------------------------------
    const Bounds& bounds() const noexcept { return bounds_; }
    bool isVisible() const noexcept { return visible_; }
    bool isEnabled() const noexcept { return enabled_; }
    void setStyle(Style s) noexcept { style_ = s; }
    void setBounds(Bounds b) noexcept { bounds_ = b; }
    void setVisible(bool v) noexcept { visible_ = v; }
    void setEnabled(bool e) noexcept { enabled_ = e; if (!e) inputError_ = false; }

private:
    bool percentage() const;
    bool frequency() const;
    bool chordMenu() const;
    void writeWithGesture(juce::RangedAudioParameter&, float physical);

    juce::AudioProcessorValueTreeState& state_;
    juce::RangedAudioParameter& parameter_;
    const juce::String id_;
    juce::String title_;
    const juce::String pageId_;
    Style style_;
    Kind kind_ = Kind::Continuous;
    Bounds bounds_;
    bool visible_ = true, enabled_ = true, inputError_ = false;
    int choiceMode_ = -1, choiceRevision_ = 0;
};
}
