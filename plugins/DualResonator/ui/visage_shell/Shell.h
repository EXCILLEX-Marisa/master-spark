#pragma once
// v3 plugin shell: header (brand, engine tabs, preset browser, file + scale buttons), MASTER
// column (Blend, scope, Dry/Wet, Output, meters + GR, Limiter, Bypass), status bar, and the engine
// pages (Resochord: ResochordPage.cpp, P4; ModalSynth: placeholder until P5).
// Coordinates: boards 01/02 of docs/ui-redesign/mockups/master-spark-ui-v3.html.
#include "VisageView.h"
#include "kit/Widgets.h"

#include <array>
#include <memory>
#include <vector>

namespace ms::ui
{
enum class Page { Global, Resochord, Modal };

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
    kit::Binding* binding(const std::string& parameterId) const { return bindings_.find ? bindings_.find(parameterId) : nullptr; }

    // Adds a frame owned by the shell; page frames are only visible while their page is shown.
    template <typename T, typename... Args> T& add(Page page, Args&&... args)
    {
        auto frame = std::make_unique<T>(ctx_, std::forward<Args>(args)...);
        auto& ref = *frame;
        addChild(frame.get());
        pages_.push_back(page);
        frames_.push_back(std::move(frame));
        ref.setVisible(page == Page::Global || (page == Page::Modal) == info_.modalPage);
        return ref;
    }
    // Topmost visible, mouse-accepting frame under a design-space point (tests, diagnostics).
    kit::KitFrame* hit(float designX, float designY) const;
    // Keeps page-level helper bindings (selection, selected-string proxies) alive with the shell.
    kit::Binding& own(std::unique_ptr<kit::Binding> binding)
    {
        ownedBindings_.push_back(std::move(binding));
        return *ownedBindings_.back();
    }

private:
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
    kit::KitFrame* statusBar_ = nullptr;
};

// ResochordPage.cpp: the v3 Resochord page (strings screen, PITCH, STRING, MODEL/EXCITE/TONE/SPACE).
void addResochordPage(ShellRoot&);
}
