#include "ControlModelBinding.h"

ControlModelBinding::ControlModelBinding(ms::model::ControlModel& model, TextEditRequest onTextEdit, std::string label)
    : model_(model), onTextEdit_(std::move(onTextEdit)), label_(std::move(label)) {}

std::string ControlModelBinding::label() const
{
    return label_.empty() ? model_.title().toUpperCase().toStdString() : label_;
}

void ControlModelBinding::begin()
{
    if (active_ || !model_.isEnabled()) return;
    active_ = true;
    model_.beginGesture();
}

void ControlModelBinding::set(float normalised)
{
    if (!active_) return;   // writes only inside a gesture, so the host always sees begin/end
    auto& parameter = model_.parameter();
    // Snap through the parameter's own range (steps, choices) before notifying the host.
    model_.setNormalised(parameter.convertTo0to1(parameter.convertFrom0to1(normalised)));
}

void ControlModelBinding::end()
{
    if (!active_) return;
    active_ = false;
    model_.endGesture();
}

std::vector<std::string> ControlModelBinding::choices() const
{
    std::vector<std::string> result;
    for (const auto& item : model_.choiceItems()) result.push_back(item.text.toStdString());
    return result;
}

int ControlModelBinding::choiceIndex() const
{
    const int selected = model_.selectedChoiceId();
    const auto items = model_.choiceItems();
    for (size_t i = 0; i < items.size(); ++i)
        if (items[i].id == selected) return static_cast<int>(i);
    return -1;
}

void ControlModelBinding::selectChoice(int index)
{
    const auto items = model_.choiceItems();
    if (index >= 0 && index < static_cast<int>(items.size()) && model_.isEnabled())
        model_.selectChoice(items[static_cast<size_t>(index)].id);
}
