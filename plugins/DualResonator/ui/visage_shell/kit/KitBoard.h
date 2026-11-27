#pragma once
// Snapshot board for the production control faces.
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
};

// Windowless render of the kit board (both skins share one code path). Returns false on failure.
bool saveKitBoardPng(FontSet fonts, int skin, float scale, const std::string& path, int* width = nullptr, int* height = nullptr);
}
