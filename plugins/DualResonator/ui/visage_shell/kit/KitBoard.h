#pragma once
// Board 03 of the v3 mockup rebuilt from the Visage kit: the P2 acceptance artefact.
#include "Widgets.h"

#include <string>
#include <vector>

namespace ms::ui::kit
{
class KitBoard final : public visage::Frame
{
public:
    explicit KitBoard(KitContext&);
    void resized() override;
    void draw(visage::Canvas&) override;
    Knob& knob(size_t index) { return *knobs_[index]; }
    size_t knobCount() const noexcept { return knobs_.size(); }
private:
    StaticBinding& binding(std::string label, float value, std::string text = {});
    template <typename T, typename... Args> T& add(Args&&... args)
    {
        auto frame = std::make_unique<T>(ctx_, std::forward<Args>(args)...);
        auto& ref = *frame;
        addChild(frame.get());
        frames_.push_back(std::move(frame));
        return ref;
    }
    KitContext& ctx_;
    std::vector<std::unique_ptr<StaticBinding>> bindings_;
    std::vector<std::unique_ptr<KitFrame>> frames_;
    std::vector<Knob*> knobs_;
};

// Windowless render of the kit board (both skins share one code path). Returns false on failure.
bool saveKitBoardPng(FontSet fonts, int skin, float scale, const std::string& path, int* width = nullptr, int* height = nullptr);
}
