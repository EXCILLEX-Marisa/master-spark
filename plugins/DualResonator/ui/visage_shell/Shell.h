#pragma once
#include "VisageView.h"
#include "kit/Widgets.h"

#include <array>
#include <map>
#include <memory>
#include <vector>

namespace ms::ui
{
class ShellRoot final : public visage::Frame
{
public:
    ShellRoot(kit::KitContext&, ShellBindings, ShellCallbacks);
    ~ShellRoot() override;
    void resized() override;
    void draw(visage::Canvas&) override;
    void setInfo(const ShellInfo&);
    void setLive(const ShellLive&);

    // Shared state for the child frames (message thread only).
    kit::KitContext& context() noexcept { return ctx_; }
    const ShellInfo& info() const noexcept { return info_; }
    const ShellLive& live() const noexcept { return live_; }
    const std::array<float, 2>& meterLevels() const noexcept { return meter_; }
    float meterGr() const noexcept { return grDisplay_; }
    float stringEnergy(int string) const noexcept { return energy_[static_cast<size_t>(string)]; }   // 0..1, with release
    const std::string& hoverTitle() const noexcept { return hoverTitle_; }
    const std::string& hoverText() const noexcept { return hoverText_; }
    const ShellCallbacks& callbacks() const noexcept { return callbacks_; }
    const ShellBindings& globalBindings() const noexcept { return bindings_; }
    kit::Binding* binding(const std::string& parameterId) const { return bindings_.find ? bindings_.find(parameterId) : nullptr; }

    // Adds a frame owned by the shell; page frames are only visible while their page is shown.
    template <typename T, typename... Args> T& add(Page page, Args&&... args)
    {
        auto frame = std::make_unique<T>(ctx_, std::forward<Args>(args)...);
        auto& ref = *frame;
        addChild(frame.get());
        pages_.push_back(page);
        frames_.push_back(std::move(frame));
        ref.setVisible(isPageVisible(page));
        return ref;
    }
    template <typename T, typename... Args>
    void addBound(Page page, const char* id, kit::DesignRect bounds, Args&&... args)
    {
        if (auto* b = binding(id))
            followVisibility(add<T>(page, bounds, *b, std::forward<Args>(args)...), *b);
    }

    // Topmost visible, mouse-accepting frame under a design-space point (tests, diagnostics).
    kit::KitFrame* hit(float designX, float designY) const;
    void followVisibility(kit::KitFrame&, const kit::Binding&);
    // Keeps page-level helper bindings (selection, selected-string proxies) alive with the shell.
    kit::Binding& own(std::unique_ptr<kit::Binding> binding)
    {
        ownedBindings_.push_back(std::move(binding));
        return *ownedBindings_.back();
    }

private:
    bool isPageVisible(Page page) const noexcept;
    void updatePageVisibility();
    kit::KitContext& ctx_;
    ShellBindings bindings_;
    ShellCallbacks callbacks_;
    ShellInfo info_;
    ShellLive live_;
    std::array<float, 2> meter_ {};
    std::array<float, 6> energy_ {};
    float grDisplay_ = 0;
    std::string hoverTitle_, hoverText_;
    std::vector<std::unique_ptr<kit::Binding>> ownedBindings_;   // declared before frames_: outlives them
    std::vector<std::unique_ptr<kit::KitFrame>> frames_;
    std::vector<Page> pages_;
    std::map<kit::KitFrame*, const kit::Binding*> visibilityBindings_;
    kit::KitFrame* statusBar_ = nullptr;
};

void addResochordPage(ShellRoot&);
void addModalPage(ShellRoot&);
void addMasterPage(ShellRoot&);
void drawFifths(kit::Painter&, const ShellRoot&, float x, float y, float radius, bool indicateSelection);
void drawPeakBars(kit::Painter&, const ShellRoot&, float x, float y, float width, float segmentHeight, float rowGap, int segments = 20);
void drawPeakValue(kit::Painter&, const ShellRoot&, float x, float baseline, float size, std::uint32_t colour, kit::Align align);
std::string midiNoteName(int midi);
}
