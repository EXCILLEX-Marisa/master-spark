#pragma once
// Binds a Visage kit widget to the framework-neutral ControlModel (P2). The kit library stays
// JUCE-free; this adapter lives in the plugin and is the only place the two meet.
#include "ui/model/ControlModel.h"
#include "ui/visage_shell/kit/Binding.h"

#include <functional>

class ControlModelBinding final : public ms::ui::kit::Binding
{
public:
    using TextEditRequest = std::function<void(ms::model::ControlModel&, ms::ui::kit::DesignRect)>;
    explicit ControlModelBinding(ms::model::ControlModel&, TextEditRequest = {}, std::string label = {});

    ms::model::ControlModel& model() noexcept { return model_; }

    float normalised() const override { return model_.normalised(); }
    std::string label() const override;
    std::string valueText() const override { return model_.displayText().toStdString(); }
    std::string help() const override { return model_.tooltip().toStdString(); }
    bool enabled() const override { return model_.isEnabled(); }
    bool inputError() const override { return model_.hasInputError(); }
    void begin() override;
    void set(float normalised) override;
    void end() override;
    void reset() override { model_.restoreDefault(); }
    std::vector<std::string> choices() const override;
    int choiceIndex() const override;
    std::string placeholder() const override { return model_.choicePlaceholder().toStdString(); }
    void selectChoice(int index) override;
    void requestTextEdit(ms::ui::kit::DesignRect rect) override { if (onTextEdit_ && model_.acceptsText()) onTextEdit_(model_, rect); }

private:
    ms::model::ControlModel& model_;
    TextEditRequest onTextEdit_;
    std::string label_;
    bool active_ = false;   // guards against an unbalanced end() (e.g. drag cancelled by a hide)
};
