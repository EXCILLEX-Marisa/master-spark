#include "ControlModelBinding.h"
#include "ui/model/EditorModel.h"
#include "dsp/ScaleQuantizer.h"

#include <cmath>

ControlModelBinding::ControlModelBinding(ms::model::ControlModel& model, TextEditRequest onTextEdit, std::string label,
                                         const ms::model::EditorModel* modalContext)
    : model_(model), onTextEdit_(std::move(onTextEdit)), label_(std::move(label)), modalContext_(modalContext) {}

bool ControlModelBinding::visible() const
{
    return modalContext_ == nullptr || modalContext_->modalControlAvailable(model_.parameterId());
}

bool ControlModelBinding::enabled() const
{
    if (modalContext_ == nullptr) return model_.isEnabled();
    const auto& id = model_.parameterId();
    const auto page = modalContext_->isModalMidiControl(id) ? ms::ui::Page::Master : ms::ui::Page::Modal;
    return modalContext_->visagePage() == page && visible() && modalContext_->modalControlEnabled(id);
}

std::string ControlModelBinding::label() const
{
    return label_.empty() ? model_.title().toStdString() : label_;
}

std::string ControlModelBinding::secondaryText() const
{
    if (model_.parameterId() != "modal_freq") return {};
    const int note = static_cast<int>(std::lround(69.0 + 12.0 * std::log2(model_.value() / 440.0)));
    return std::string(ScaleQuantizer::noteNames[note % 12]) + std::to_string(note / 12 - 1);
}

void ControlModelBinding::begin()
{
    if (active_ || !enabled()) return;
    active_ = true;
    model_.beginGesture();
}

void ControlModelBinding::set(float normalised)
{
    if (!active_ || !enabled()) return;   // writes only inside a gesture, so the host always sees begin/end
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
    if (index >= 0 && index < static_cast<int>(items.size()) && enabled())
        model_.selectChoice(items[static_cast<size_t>(index)].id);
}
