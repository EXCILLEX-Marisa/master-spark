#include "ParameterControl.h"

using ms::model::Kind;

ParameterControl::ParameterControl(juce::AudioProcessorValueTreeState& state, ms::model::ControlModel& model)
    : model_(model), appliedStyle_(model.style())
{
    const auto& id = model_.parameterId();
    const auto name = model_.parameterName();
    setComponentID(id);
    setTitle(model_.title());
    setDescription(name);
    const bool modal = model_.isModal();
    slider_.getProperties().set("modal", modal);
    readout_.getProperties().set("modal", modal);
    toggle_.getProperties().set("modal", modal);
    readout_.getProperties().set("readout", true);
    slider_.setComponentID(id + ".slider");
    readout_.setComponentID(id + ".readout");
    editor_.setComponentID(id + ".edit");
    combo_.setComponentID(id + ".choice");
    toggle_.setComponentID(id + ".toggle");
    slider_.setTitle(name);
    readout_.setTitle("Edit " + name);
    combo_.setTitle(name);
    toggle_.setTitle(name);
    if (model_.kind() == Kind::Choice)
    {
        addAndMakeVisible(combo_);
        if (model_.usesContextualChoice())
        {
            // Contextual menu: items and selection come from the model; writes go through it.
            combo_.onChange = [this] { model_.selectChoice(combo_.getSelectedId()); };
            rebuildChoices();
        }
        else
        {
            for (const auto& item : model_.choiceItems()) combo_.addItem(item.text, item.id);
            comboAttachment_ = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(state, id, combo_);
        }
    }
    else if (model_.kind() == Kind::Toggle)
    {
        toggle_.setButtonText(model_.title());
        addAndMakeVisible(toggle_);
        buttonAttachment_ = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(state, id, toggle_);
    }
    else
    {
        slider_.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
        slider_.setScrollWheelEnabled(false);
        slider_.setPopupMenuEnabled(false);
        slider_.setPopupDisplayEnabled(false, false, nullptr);
        slider_.onValueChange = [this] { updateReadout(); };
        addAndMakeVisible(slider_);
        addAndMakeVisible(readout_);
        if (model_.usesModelRail())
        {
            slider_.setRange(0.0, model_.parameter().getNormalisableRange().end);
            slider_.onDragStart = [this] { railGesture_ = true; model_.beginGesture(); };
            slider_.onDragEnd = [this] { railGesture_ = false; model_.endGesture(); };
            slider_.onValueChange = [this]
            {
                if (!railGesture_) model_.beginGesture();
                model_.setNormalised(static_cast<float>(slider_.valueToProportionOfLength(slider_.getValue())));
                if (!railGesture_) model_.endGesture();
                updateReadout();
            };
        }
        else
            sliderAttachment_ = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(state, id, slider_);
        slider_.setDoubleClickReturnValue(true, model_.doubleClickDefault());
        addChildComponent(editor_);
        editor_.onCommit = [this](const juce::String& value) { return commitText(value); };
        editor_.onCancel = [this] { cancelEdit(); };
    }
    applyStyle();
    const auto help = model_.tooltip();
    slider_.setTooltip(help);
    readout_.setTooltip(model_.readoutTooltip());
    combo_.setTooltip(help);
    toggle_.setTooltip(help);
    for (auto* child : getChildren()) child->addMouseListener(this, true);
    syncFromModel();
}

ParameterControl::~ParameterControl()
{
    for (auto* child : getChildren()) child->removeMouseListener(this);
}

void ParameterControl::applyStyle()
{
    const auto style = model_.style();
    appliedStyle_ = style;
    readout_.getProperties().set("alignRight", style == Style::Channel);
    readout_.getProperties().set("fontSize", style == Style::Frequency ? 17.0f : style == Style::Macro ? 18.0f : 13.0f);
    if (model_.usesModelRail())
    {
        slider_.setSliderStyle(juce::Slider::LinearHorizontal);
        updateReadout();
    }
    else if (sliderAttachment_)
    {
        slider_.setSliderStyle(style == Style::Macro ? juce::Slider::RotaryHorizontalVerticalDrag
            : style == Style::Fader ? juce::Slider::LinearVertical : juce::Slider::LinearHorizontal);
        updateReadout();
    }
}

void ParameterControl::rebuildChoices()
{
    if (choiceRevision_ == model_.choiceRevision() && combo_.getNumItems() > 0) return;
    choiceRevision_ = model_.choiceRevision();
    combo_.clear(juce::dontSendNotification);
    combo_.setTextWhenNothingSelected(model_.choicePlaceholder());
    for (const auto& item : model_.choiceItems()) combo_.addItem(item.text, item.id);
    setTitle(model_.title());
    repaint();
}

void ParameterControl::syncFromModel()
{
    if (model_.style() != appliedStyle_) applyStyle();
    const auto& b = model_.bounds();
    const juce::Rectangle<int> bounds(b.x, b.y, b.w, b.h);
    if (getBounds() != bounds) setBounds(bounds);
    if (isEnabled() != model_.isEnabled()) setEnabled(model_.isEnabled());
    if (isVisible() != model_.isVisible())
    {
        if (!model_.isVisible()) cancelEdit();
        setVisible(model_.isVisible());
    }
    if (model_.usesContextualChoice())
    {
        rebuildChoices();
        combo_.setSelectedId(model_.selectedChoiceId(), juce::dontSendNotification);
    }
    if (model_.usesModelRail() && !railGesture_ && slider_.getValue() != model_.value())
    {
        slider_.setValue(model_.value(), juce::dontSendNotification);
        updateReadout();
    }
}

void ParameterControl::updateReadout()
{
    const auto text = model_.displayText();
    readout_.setButtonText(text);
    if (model_.style() == Style::Macro) readout_.getProperties().set("fontSize", text.length() > 16 ? 14.0f : 18.0f);
    resized();
    repaint();
}

void ParameterControl::paint(juce::Graphics& graphics)
{
    auto* look = dynamic_cast<ResonatorLookAndFeel*>(&getLookAndFeel());
    const auto palette = look != nullptr ? look->palette() : ResonatorPalette::forSkin(0);
    const auto style = model_.style();
    if (style == Style::Field && sliderAttachment_)
    {
        graphics.setColour(palette.raised);
        graphics.fillRoundedRectangle(readout_.getBounds().toFloat(), 4.0f);
    }
    if (!buttonAttachment_)
    {
        graphics.setColour(palette.muted);
        graphics.setFont(ResonatorLookAndFeel::font(style == Style::Channel ? 11.5f : 12.5f));
        // 0.6.21: Level（Fader）字样与全宽滑块居中对齐。
        const auto titleJust = (style == Style::Macro || style == Style::Fader)
                                   ? juce::Justification::centred : juce::Justification::centredLeft;
        graphics.drawText(model_.title(), 2, 0, getWidth() - 4, 19, titleJust, true);
    }
    if (model_.hasInputError())
    {
        graphics.setColour(palette.warning);
        graphics.setFont(ResonatorLookAndFeel::font(10.5f));
        graphics.drawText("Invalid / Esc", 2, getHeight() - 13, getWidth() - 4, 13, juce::Justification::centredLeft);
    }
}

void ParameterControl::resized()
{
    auto bounds = getLocalBounds().reduced(2, 0);
    const auto style = model_.style();
    const auto fitValue = [this](juce::Rectangle<int> slot)
    {
        const auto font = ResonatorLookAndFeel::font(static_cast<float>(readout_.getProperties()["fontSize"]));
        const int width = juce::jmin(slot.getWidth(), juce::GlyphArrangement::getStringWidthInt(font, readout_.getButtonText()) + 10);
        readout_.setBounds(slot.withSizeKeepingCentre(juce::jmax(0, width), juce::jmin(24, slot.getHeight())));
        editor_.setBounds(readout_.getBounds());
    };
    if (buttonAttachment_)
    {
        toggle_.setBounds(bounds.withSizeKeepingCentre(bounds.getWidth(), 32));
        return;
    }
    if (style == Style::Channel && sliderAttachment_)
    {
        fitValue({bounds.getX(), 17, bounds.getWidth(), 23});
        slider_.setBounds(bounds.getX(), 40, bounds.getWidth(), juce::jmax(22, getHeight() - 40));
        editor_.setBounds(readout_.getBounds());
        return;
    }
    bounds.removeFromTop(21);
    if (style == Style::Fader)
    {
        fitValue(bounds.removeFromBottom(26));
        slider_.setBounds(bounds.reduced(10, 3));
        editor_.setBounds(readout_.getBounds());
        return;
    }
    if (model_.kind() == Kind::Choice)
    {
        combo_.setBounds(bounds.removeFromTop(32));
        return;
    }
    if (style == Style::Macro)
    {
        fitValue(bounds.removeFromBottom(26));
        slider_.setBounds(bounds);
    }
    else if (style == Style::Blend)
    {
        fitValue(bounds.removeFromTop(27));
        slider_.setBounds(bounds.removeFromTop(24));
    }
    else
    {
        fitValue(bounds.removeFromTop(style == Style::Frequency ? 33 : 26));
        slider_.setBounds(bounds.removeFromTop(18));
    }
    editor_.setBounds(readout_.getBounds());
}

void ParameterControl::beginEdit()
{
    if ((!sliderAttachment_ && !model_.usesModelRail()) || !model_.isEnabled() || !isEnabled()) return;
    editing_ = true;
    model_.clearInputError();
    readout_.setVisible(false);
    editor_.setVisible(true);
    editor_.toFront(true);
    editor_.begin(juce::String(model_.value(), 9));
    repaint();
}

bool ParameterControl::commitText(const juce::String& input)
{
    if ((!sliderAttachment_ && !model_.usesModelRail()) || !isEnabled()) return false;
    if (!model_.commitText(input))
    {
        if (editing_) editor_.focusAndSelectAll();
        repaint();
        return false;
    }
    slider_.setValue(model_.value(), juce::dontSendNotification);
    updateReadout();
    cancelEdit();
    return true;
}

void ParameterControl::cancelEdit()
{
    if (!editing_ && !model_.hasInputError()) return;
    editing_ = false;
    model_.clearInputError();
    editor_.close();
    readout_.setVisible(true);
    repaint();
}

void ParameterControl::enablementChanged()
{
    if (!isEnabled()) cancelEdit();
}

void ParameterControl::mouseDoubleClick(const juce::MouseEvent& event)
{
    if (event.originalComponent == &readout_ && !event.mods.isPopupMenu()) beginEdit();
}

void ParameterControl::mouseDown(const juce::MouseEvent& event)
{
    if (!event.mods.isPopupMenu() || !isEnabled()) return;
    juce::PopupMenu menu;
    menu.setLookAndFeel(&getLookAndFeel());
    menu.addItem(1, "Restore default");
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(this),
        [safe = juce::Component::SafePointer<ParameterControl>(this)](int result)
        {
            if (safe == nullptr || result != 1) return;
            safe->model_.restoreDefault();
            safe->syncFromModel();
        });
}
