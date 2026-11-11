#include "ResonatorLookAndFeel.h"
#include "BinaryData.h"

ResonatorPalette ResonatorPalette::forSkin(int skin)
{
    if (skin == 1)
        return {juce::Colour(0xffe9e7e1), juce::Colour(0xfff7f5ef), juce::Colour(0xffe2e4dc), juce::Colour(0xffb3bcb4),
                juce::Colour(0xff26312e), juce::Colour(0xff53635b), juce::Colour(0xff286e60), juce::Colour(0xff70558f), juce::Colour(0xffa33c32)};
    return {juce::Colour(0xff171d20), juce::Colour(0xff20282c), juce::Colour(0xff2a3439), juce::Colour(0xff414f56),
            juce::Colour(0xffecf1f2), juce::Colour(0xffb0bfc5), juce::Colour(0xff8ed8ca), juce::Colour(0xffcab9eb), juce::Colour(0xfff0a39a)};
}

ResonatorLookAndFeel::ResonatorLookAndFeel()
    : typeface_(font(12.0f).getTypefacePtr())
{
    setSkin(0);
}

juce::Font ResonatorLookAndFeel::font(float height)
{
    static const auto typeface = juce::Typeface::createSystemTypefaceFor(BinaryData::InterMedium_ttf, BinaryData::InterMedium_ttfSize);
    return juce::Font(juce::FontOptions(typeface).withHeight(height));
}

void ResonatorLookAndFeel::setSkin(int skin)
{
    palette_ = ResonatorPalette::forSkin(skin);
    setColour(juce::ComboBox::backgroundColourId, palette_.raised);
    setColour(juce::ComboBox::textColourId, palette_.text);
    setColour(juce::ComboBox::outlineColourId, palette_.border);
    setColour(juce::ComboBox::focusedOutlineColourId, palette_.strings);
    setColour(juce::ComboBox::arrowColourId, palette_.muted);
    setColour(juce::PopupMenu::backgroundColourId, palette_.panel);
    setColour(juce::PopupMenu::textColourId, palette_.text);
    setColour(juce::PopupMenu::highlightedBackgroundColourId, palette_.raised);
    setColour(juce::PopupMenu::highlightedTextColourId, palette_.text);
    setColour(juce::TextEditor::backgroundColourId, palette_.panel);
    setColour(juce::TextEditor::textColourId, palette_.text);
    setColour(juce::TextEditor::outlineColourId, palette_.border);
    setColour(juce::TextEditor::focusedOutlineColourId, palette_.strings);
    setColour(juce::TextEditor::highlightColourId, palette_.strings.withAlpha(0.25f));
    setColour(juce::CaretComponent::caretColourId, palette_.text);
    setColour(juce::TooltipWindow::backgroundColourId, palette_.panel);
    setColour(juce::TooltipWindow::textColourId, palette_.text);
    setColour(juce::TooltipWindow::outlineColourId, palette_.border);
    setColour(juce::ScrollBar::thumbColourId, palette_.border);
    setColour(juce::ScrollBar::backgroundColourId, palette_.canvas);
    setColour(juce::Label::textColourId, palette_.text);
}

juce::Typeface::Ptr ResonatorLookAndFeel::getTypefaceForFont(const juce::Font&) { return typeface_; }
juce::Font ResonatorLookAndFeel::getComboBoxFont(juce::ComboBox&) { return font(12.0f); }
juce::Font ResonatorLookAndFeel::getPopupMenuFont() { return font(13.0f); }

// 0.6.21: 悬停参数说明 = 界面同款 Inter 字体 + 皮肤配色（替代系统默认 Tahoma）。
void ResonatorLookAndFeel::drawTooltip(juce::Graphics& graphics, const juce::String& text, int width, int height)
{
    auto bounds = juce::Rectangle<float>(0.0f, 0.0f, static_cast<float>(width), static_cast<float>(height));
    bounds.reduce(0.5f, 0.5f);
    graphics.setColour(palette_.panel);
    graphics.fillRoundedRectangle(bounds, 4.0f);
    graphics.setColour(palette_.border);
    graphics.drawRoundedRectangle(bounds, 4.0f, 1.0f);

    const auto lines = juce::StringArray::fromLines(text.replace("\r\n", "\n"));
    const float lineHeight = 15.5f;
    const float totalHeight = static_cast<float>(lines.size()) * lineHeight;
    auto textArea = bounds.reduced(8.0f, 6.0f).withHeight(juce::jmin(totalHeight, bounds.getHeight() - 12.0f));
    graphics.setColour(palette_.text);
    graphics.setFont(font(12.5f));
    graphics.drawFittedText(text, textArea.toNearestIntEdges(),
                            juce::Justification::centredLeft, lines.size(), 0.9f);
}

void ResonatorLookAndFeel::drawButtonBackground(juce::Graphics& graphics, juce::Button& button,
                                               const juce::Colour&, bool hover, bool down)
{
    auto bounds = button.getLocalBounds().toFloat().reduced(0.5f);
    const bool readout = static_cast<bool>(button.getProperties().getWithDefault("readout", false));
    graphics.setColour(button.getToggleState() || hover || down ? palette_.raised
                                                               : readout ? palette_.canvas.withAlpha(0.0f) : palette_.panel);
    graphics.fillRoundedRectangle(bounds, 4.0f);
    if (button.hasKeyboardFocus(false))
    {
        graphics.setColour(palette_.strings);
        graphics.drawRoundedRectangle(bounds.reduced(1.0f), 4.0f, 2.0f);
    }
}

void ResonatorLookAndFeel::drawButtonText(juce::Graphics& graphics, juce::TextButton& button, bool, bool)
{
    const auto accent = static_cast<bool>(button.getProperties().getWithDefault("modal", false)) ? palette_.modal : palette_.strings;
    graphics.setColour(!button.isEnabled() ? palette_.muted : button.getToggleState() ? accent : palette_.text);
    const float size = static_cast<float>(button.getProperties().getWithDefault("fontSize", 12.0f));
    graphics.setFont(font(size));
    const auto justification = static_cast<bool>(button.getProperties().getWithDefault("alignRight", false))
        ? juce::Justification::centredRight : juce::Justification::centred;
    graphics.drawText(button.getButtonText(), button.getLocalBounds().reduced(5, 0), justification, true);
}

void ResonatorLookAndFeel::drawToggleButton(juce::Graphics& graphics, juce::ToggleButton& button, bool hover, bool)
{
    const auto accent = static_cast<bool>(button.getProperties().getWithDefault("modal", false)) ? palette_.modal : palette_.strings;
    const float center = static_cast<float>(button.getHeight()) * 0.5f;
    graphics.setColour(button.getToggleState() ? accent.withAlpha(0.22f) : palette_.raised);
    graphics.fillRoundedRectangle(4.0f, center - 8.0f, 30.0f, 16.0f, 8.0f);
    graphics.setColour(button.getToggleState() ? accent : palette_.muted);
    graphics.fillEllipse(button.getToggleState() ? 23.0f : 8.0f, center - 4.0f, 8.0f, 8.0f);
    graphics.setColour(button.isEnabled() ? palette_.text : palette_.muted);
    graphics.setFont(font(11.5f));
    graphics.drawText(button.getButtonText(), 42, 0, button.getWidth() - 44, button.getHeight(), juce::Justification::centredLeft, true);
    if (hover || button.hasKeyboardFocus(false))
    {
        graphics.setColour(button.hasKeyboardFocus(false) ? accent : palette_.border);
        graphics.drawRoundedRectangle(button.getLocalBounds().toFloat().reduced(1.0f), 4.0f, 1.0f);
    }
}

void ResonatorLookAndFeel::drawRotarySlider(juce::Graphics& graphics, int left, int top, int width, int height,
                                           float position, float start, float end, juce::Slider& slider)
{
    const auto bounds = juce::Rectangle<float>(static_cast<float>(left), static_cast<float>(top),
                                               static_cast<float>(width), static_cast<float>(height)).reduced(5.0f);
    const float radius = juce::jmin(bounds.getWidth(), bounds.getHeight()) * 0.5f;
    if (radius < 3.0f) return;
    const float centerX = bounds.getCentreX(), centerY = bounds.getCentreY();
    const float angle = start + position * (end - start);
    const auto accent = static_cast<bool>(slider.getProperties().getWithDefault("modal", false)) ? palette_.modal : palette_.strings;
    juce::Path track, active;
    track.addCentredArc(centerX, centerY, radius, radius, 0.0f, start, end, true);
    active.addCentredArc(centerX, centerY, radius, radius, 0.0f, start, angle, true);
    graphics.setColour(palette_.border);
    graphics.strokePath(track, juce::PathStrokeType(3.0f));
    graphics.setColour(slider.isEnabled() ? accent : palette_.muted);
    graphics.strokePath(active, juce::PathStrokeType(3.0f));
    graphics.setColour(palette_.raised);
    graphics.fillEllipse(centerX - radius * .73f, centerY - radius * .73f, radius * 1.46f, radius * 1.46f);
    graphics.setColour(slider.isEnabled() ? accent : palette_.muted);
    graphics.drawLine(centerX + radius * .32f * std::sin(angle), centerY - radius * .32f * std::cos(angle),
                      centerX + radius * .78f * std::sin(angle), centerY - radius * .78f * std::cos(angle), 2.5f);
}

void ResonatorLookAndFeel::drawLinearSlider(juce::Graphics& graphics, int left, int top, int width, int height,
                                           float position, float, float, juce::Slider::SliderStyle style, juce::Slider& slider)
{
    const auto accent = static_cast<bool>(slider.getProperties().getWithDefault("modal", false)) ? palette_.modal : palette_.strings;
    if (style == juce::Slider::LinearVertical)
    {
        const float centerX = static_cast<float>(left) + static_cast<float>(width) * 0.5f;
        const float bottom = static_cast<float>(top + height);
        graphics.setColour(palette_.border);
        graphics.fillRoundedRectangle(centerX - 2.0f, static_cast<float>(top), 4.0f, static_cast<float>(height), 2.0f);
        graphics.setColour(slider.isEnabled() ? accent : palette_.muted);
        graphics.fillRoundedRectangle(centerX - 2.0f, position, 4.0f, juce::jmax(0.0f, bottom - position), 2.0f);
        graphics.setColour(palette_.raised);
        graphics.fillRoundedRectangle(centerX - 13.0f, position - 8.0f, 26.0f, 16.0f, 3.0f);
        graphics.setColour(slider.isEnabled() ? accent : palette_.muted);
        graphics.drawLine(centerX - 8.0f, position, centerX + 8.0f, position, 2.0f);
        return;
    }
    const float centerY = static_cast<float>(top) + static_cast<float>(height) * 0.5f;
    const float first = static_cast<float>(left), last = static_cast<float>(left + width);
    graphics.setColour(palette_.border);
    graphics.drawLine(first, centerY, last, centerY, 2.0f);
    graphics.setColour(slider.isEnabled() ? accent : palette_.muted);
    const float origin = slider.getMinimum() < 0.0 && slider.getMaximum() > 0.0
        ? first + static_cast<float>(slider.valueToProportionOfLength(0.0)) * static_cast<float>(width) : first;
    graphics.drawLine(origin, centerY, position, centerY, 2.0f);
    graphics.fillRoundedRectangle(position - 2.5f, centerY - 6.0f, 5.0f, 12.0f, 2.0f);
}
