#include "Shell.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace ms::ui
{
using namespace kit;

std::string midiNoteName(int midi)
{
    constexpr const char* notes[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    if (midi < 0 || midi > 127) return "—";
    return std::string(notes[midi % 12]) + std::to_string(midi / 12 - 1);
}

namespace
{
visage::Palette makePopupPalette(const Theme& theme)
{
    using Menu = visage::PopupMenu;
    visage::Palette palette;
    palette.setColor(Menu::PopupMenuBackground, visage::Color(theme.surface));
    palette.setColor(Menu::PopupMenuBorder, visage::Color(theme.track));
    palette.setColor(Menu::PopupMenuText, visage::Color(theme.ink));
    palette.setColor(Menu::PopupMenuDisabledText, visage::Color(theme.ink3));
    palette.setColor(Menu::PopupMenuSelection, visage::Color(theme.surface2));
    palette.setColor(Menu::PopupMenuSelectionText, visage::Color(theme.ink));
    palette.setColor(Menu::PopupMenuSeparator, visage::Color(theme.line));
    return palette;
}

std::string fixed(float v, int decimals)
{
    char buffer[32];
    std::snprintf(buffer, sizeof(buffer), "%.*f", decimals, static_cast<double>(v));
    return buffer;
}

// Meter scale: -48..0 dBFS -> 0..1.
float meterFraction(float linear)
{
    if (!(linear > 0.0f)) return 0.0f;
    return std::clamp((20.0f * std::log10(linear) + 48.0f) / 48.0f, 0.0f, 1.0f);
}

std::string fitText(Painter& p, std::string value, float size, float available, bool bold = false)
{
    if (p.textWidth(value, size, bold) <= available) return value;
    constexpr auto ellipsis = "…";
    do
    {
        auto last = value.size() - 1;
        while (last > 0 && (static_cast<unsigned char>(value[last]) & 0xc0) == 0x80) --last;
        value.resize(last);
    }
    while (!value.empty() && p.textWidth(value + ellipsis, size, bold) > available);
    return value + ellipsis;
}

class EngineTab final : public KitFrame
{
public:
    EngineTab(KitContext& ctx, DesignRect r, ShellRoot& root, Page page, const char* label, Token accent, Command command)
        : KitFrame(ctx, r), root_(root), page_(page), label_(label), accent_(accent), command_(command) {}
    void draw(visage::Canvas& canvas) override
    {
        Painter p(canvas, ctx_);
        const auto& t = p.theme();
        const bool selected = root_.info().page == page_;
        if (selected) { p.colour(t.surface); p.fill(1, 0, rect_.w - 2, rect_.h); }
        p.colour(t.line); p.fill(0, 11, 1, rect_.h - 20);
        p.text(label_, rect_.w * 0.5f, 31, 13, selected ? t.ink : t.ink2, Align::Centre, selected);
        if (selected) { p.colour(t.*accent_); p.fill(17, rect_.h - 2.5f, rect_.w - 34, 1.6f); }
    }
    void mouseDown(const visage::MouseEvent& e) override
    {
        if (e.isLeftButton() && root_.callbacks().onCommand) root_.callbacks().onCommand(command_);
    }
    void mouseEnter(const visage::MouseEvent&) override { ctx_.hover({}, {}); }
private:
    ShellRoot& root_;
    Page page_;
    const char* label_;
    Token accent_;
    Command command_;
};

class HeaderButton final : public KitFrame
{
public:
    HeaderButton(KitContext& ctx, DesignRect r, ShellRoot& root, std::string label, Command command, std::string help)
        : KitFrame(ctx, r), root_(root), label_(std::move(label)), command_(command), help_(std::move(help)) {}
    void draw(visage::Canvas& canvas) override
    {
        Painter p(canvas, ctx_);
        const auto& t = p.theme();
        const float w = rect_.w, h = rect_.h;
        if (pressed_ || hover_) { p.colour(t.surface2); p.fill(0, 0, w, h); }
        p.text(label_, w * 0.5f, h * 0.5f + 4, 11, t.ink2, Align::Centre);
    }
    void mouseDown(const visage::MouseEvent& e) override { pressed_ = e.isLeftButton(); redraw(); }
    void mouseUp(const visage::MouseEvent& e) override
    {
        const bool fire = pressed_ && e.position.x >= 0 && e.position.y >= 0 && e.position.x <= width() && e.position.y <= height();
        pressed_ = false;
        redraw();
        if (fire && root_.callbacks().onCommand) root_.callbacks().onCommand(command_);
    }
    void mouseEnter(const visage::MouseEvent&) override { hover_ = true; ctx_.hover(label_, help_); redraw(); }
    void mouseExit(const visage::MouseEvent&) override { hover_ = false; redraw(); }
private:
    ShellRoot& root_;
    std::string label_;
    Command command_;
    std::string help_;
    bool pressed_ = false, hover_ = false;
};

class PresetBrowser final : public KitFrame
{
public:
    PresetBrowser(KitContext& ctx, DesignRect r, ShellRoot& root) : KitFrame(ctx, r), root_(root) {}
    void draw(visage::Canvas& canvas) override
    {
        Painter p(canvas, ctx_);
        const auto& t = p.theme();
        const auto& info = root_.info();
        const float w = rect_.w, h = rect_.h;
        p.colour(t.line); p.fill(0, 0, 1, h); p.fill(w - 1, 0, 1, h);
        p.text("‹", 16, h * 0.5f + 6, 18, t.ink, Align::Centre);
        p.text("›", w - 16, h * 0.5f + 6, 18, t.ink, Align::Centre);
        const bool listed = info.presetIndex >= 0 && info.presetIndex < static_cast<int>(info.presets.size());
        const auto& name = listed ? info.presets[static_cast<size_t>(info.presetIndex)].name : info.presetName;
        p.text(fitText(p, name, 13, w - 64, true), w * 0.5f, h * 0.5f + 5, 13, t.ink, Align::Centre, true);
    }
    void mouseDown(const visage::MouseEvent& e) override
    {
        if (!e.isLeftButton()) return;
        const auto& cb = root_.callbacks();
        const float x = designX(e);
        if (x < 26.0f) { if (cb.onCommand) cb.onCommand(Command::PresetPrevious); return; }
        if (x > rect_.w - 26.0f) { if (cb.onCommand) cb.onCommand(Command::PresetNext); return; }
        const auto& presets = root_.info().presets;
        if (presets.empty()) return;
        // Grouped by tag, in library order; option id = index + 1.
        visage::PopupMenu menu;
        std::vector<std::string> tags;
        for (const auto& item : presets)
            if (std::find(tags.begin(), tags.end(), item.tag) == tags.end()) tags.push_back(item.tag);
        for (const auto& tag : tags)
        {
            visage::PopupMenu group(tag);
            for (size_t i = 0; i < presets.size(); ++i)
                if (presets[i].tag == tag)
                    group.addOption(static_cast<int>(i) + 1, presets[i].name).select(static_cast<int>(i) == root_.info().presetIndex);
            menu.addSubMenu(group);
        }
        menu.onSelection() = [this](int id) { if (root_.callbacks().onPresetSelected) root_.callbacks().onPresetSelected(id - 1); };
        menu.show(this, { 0.0f, rect_.h * ctx_.k });
    }
    void mouseEnter(const visage::MouseEvent&) override
    {
        const auto& info = root_.info();
        const bool listed = info.presetIndex >= 0 && info.presetIndex < static_cast<int>(info.presets.size());
        ctx_.hover("PRESET", listed && !info.presets[static_cast<size_t>(info.presetIndex)].help.empty()
                                 ? info.presets[static_cast<size_t>(info.presetIndex)].help
                                 : "Click the name to browse, arrows to step. Load / Save use .resonator files.");
    }
private:
    ShellRoot& root_;
};

class StatusBar final : public KitFrame
{
public:
    StatusBar(KitContext& ctx, DesignRect r, ShellRoot& root) : KitFrame(ctx, r), root_(root) { setIgnoresMouseEvents(true, false); }
    void draw(visage::Canvas& canvas) override
    {
        Painter p(canvas, ctx_);
        const auto& t = p.theme();
        const auto& info = root_.info();
        const auto& live = root_.live();
        const bool master = info.page == Page::Master;
        const bool host = !info.statusTitle.empty();
        const float left = master ? 747 : 870;
        p.text(live.lastNote >= 0 ? "MIDI " + midiNoteName(live.lastNote) : "MIDI —", left, 27, 10, t.ink2);
        const auto rate = live.sampleRate > 0 ? fixed(live.sampleRate / 1000, std::fmod(live.sampleRate, 1000) == 0 ? 0 : 1) + " kHz" : "—";
        p.text(rate, master ? 901 : 969, 27, 10, t.ink2, Align::Centre);
        p.number("CPU " + fixed(live.load * 100, 1) + " %", 1060, 27, 10, t.ink2, Align::Right);
        if (!master)
        {
            p.colour(t.line); p.fill(675, 11, 1, 22);
            drawPeakBars(p, root_, 689, 16, 96, 4.0f, 6.5f);
            drawPeakValue(p, root_, 795, 26, 10, t.ink2, Align::Left);
            p.text(live.bypassed ? "Bypassed" : info.page == Page::Modal ? "ModalSynth" : "Resochord", 20, 27, 12,
                   live.bypassed ? t.warning : t.ink2, Align::Left, true);
        }
        else if (live.bypassed)
            p.text("Bypassed", 688, 27, 10, t.warning, Align::Right);
        const auto& help = host ? info.statusText : root_.hoverText();
        const auto& title = host ? info.statusTitle : root_.hoverTitle();
        if (!title.empty() && !help.empty())
        {
            // A single transient help line in the footer, below the control readouts.
            const float x = master ? 740.0f : 20.0f;
            const float y = master ? 40.0f : 42.0f;
            p.text(fitText(p, title + " · " + help, 9, master ? 320.0f : 860.0f),
                   x, y, 9, host ? t.coral : t.ink2);
        }
    }
private:
    ShellRoot& root_;
};
}

void drawPeakBars(Painter& p, const ShellRoot& root, float x, float y, float w, float height, float rowGap, int segments)
{
    const auto& t = p.theme();
    const float count = static_cast<float>(segments);
    const float step = w / count;
    for (size_t ch = 0; ch < 2; ++ch)
        for (int i = 0; i < segments; ++i)
        {
            const bool on = static_cast<float>(i) / count < root.meterLevels()[ch] - 0.0001f;
            p.colour(on ? t.master : t.line);
            p.fill(x + static_cast<float>(i) * step, y + static_cast<float>(ch) * rowGap, step - 1.4f, height);
        }
}

void drawPeakValue(Painter& p, const ShellRoot& root, float x, float baseline, float size, std::uint32_t colour, Align align)
{
    const auto& peak = root.live().peak;
    const float linear = std::max(peak[0], peak[1]);
    if (linear > 0)
    {
        p.number(fixed(20 * std::log10(linear), 1) + " dBFS", x, baseline, size, colour, align);
        return;
    }

    // The bundled Inter face has no usable infinity glyph in Visage.
    const float signWidth = 1.22f * size;
    if (align == Align::Right) x -= signWidth + p.textWidth("dBFS", size, false);
    const float Y = baseline - 0.33f * size;
    p.colour(colour);
    p.segment(x, Y, x + 0.33f * size, Y, 0.078f * size);
    const float center = x + 0.71f * size;
    std::vector<float> curve;
    curve.reserve(50);
    for (int i = 0; i <= 24; ++i)
    {
        const float angle = static_cast<float>(i) * 6.2831853f / 24.0f;
        curve.push_back(center + 0.28f * size * std::sin(angle));
        curve.push_back(Y + 0.11f * size * std::sin(2.0f * angle));
    }
    p.polyline(curve, 0.076f * size, colour);
    p.text("dBFS", x + signWidth, baseline, size, colour);
}

ShellRoot::ShellRoot(KitContext& ctx, ShellBindings bindings, ShellCallbacks callbacks)
    : ctx_(ctx), bindings_(bindings), callbacks_(std::move(callbacks))
{
    ctx_.popupPalettes = { makePopupPalette(kCarbon), makePopupPalette(kLimestone) };
    setPalette(&ctx_.popupPalettes[ctx_.skin == 1 ? 1 : 0]);
    ctx_.onHover = [this](const std::string& title, const std::string& help)
    {
        hoverTitle_ = title;
        hoverText_ = help;
        if (statusBar_) statusBar_->redraw();
    };
    const auto global = Page::Global;
    add<EngineTab>(global, DesignRect { 225, 0, 126, 52.5f }, *this, Page::Master, "Master Play", &Theme::master, Command::ShowMaster);
    add<EngineTab>(global, DesignRect { 351, 0, 126, 52.5f }, *this, Page::Resochord, "Resochord", &Theme::reso, Command::ShowResochord);
    add<EngineTab>(global, DesignRect { 477, 0, 126, 52.5f }, *this, Page::Modal, "ModalSynth", &Theme::modal, Command::ShowModal);
    add<PresetBrowser>(global, DesignRect { 603, 10, 158, 33 }, *this);
    add<HeaderButton>(global, DesignRect { 765, 7, 64, 40 }, *this, "Load", Command::Load, "Load a .resonator preset.");
    add<HeaderButton>(global, DesignRect { 832, 7, 64, 40 }, *this, "Save", Command::Save, "Save the sound as a .resonator preset.");
    add<HeaderButton>(global, DesignRect { 900, 7, 62, 40 }, *this, "Clear", Command::Clear, "Clear resonator tails and MIDI state.");
    add<HeaderButton>(global, DesignRect { 973, 7, 82, 40 }, *this, "Settings", Command::Settings, "Theme, UI scale and renderer.");

    addMasterPage(*this);
    addResochordPage(*this);
    addModalPage(*this);

    statusBar_ = &add<StatusBar>(global, DesignRect { 0, 679.5f, 1080, 40.5f }, *this);
    const auto engines = Page::EngineFooter;
    if (bindings_.blend)
        add<Knob>(engines, DesignRect { 195, 681, 174, 34 }, *bindings_.blend, &Theme::master, ControlFace::BlendTrack);
    if (bindings_.mix)
    {
        add<Knob>(Page::Master, DesignRect { 122, 681, 105, 34 }, *bindings_.mix, &Theme::master, ControlFace::CompactArc);
        add<Knob>(engines, DesignRect { 420, 681, 105, 34 }, *bindings_.mix, &Theme::master, ControlFace::CompactArc);
    }
    if (bindings_.output)
    {
        add<Knob>(Page::Master, DesignRect { 482, 681, 105, 34 }, *bindings_.output, &Theme::master, ControlFace::CompactArc);
        add<Knob>(engines, DesignRect { 551, 681, 105, 34 }, *bindings_.output, &Theme::master, ControlFace::CompactArc);
    }
}

ShellRoot::~ShellRoot()
{
    ctx_.onHover = nullptr;
    for (auto& frame : frames_)
    {
        frame->cancelInteraction();
        removeChild(frame.get());
    }
}

void ShellRoot::resized()
{
    ctx_.k = width() / static_cast<float>(kDesignWidth);
    for (auto& frame : frames_) frame->layout();
}

void ShellRoot::followVisibility(kit::KitFrame& frame, const kit::Binding& binding)
{
    visibilityBindings_.emplace(&frame, &binding);
}

bool ShellRoot::isPageVisible(Page page) const noexcept
{
    return page == Page::Global || page == info_.page || (page == Page::EngineFooter && info_.page != Page::Master);
}

void ShellRoot::updatePageVisibility()
{
    for (size_t i = 0; i < frames_.size(); ++i)
    {
        auto& frame = *frames_[i];
        const auto found = visibilityBindings_.find(&frame);
        const bool available = found == visibilityBindings_.end() || found->second->visible();
        const bool onPage = isPageVisible(pages_[i]);
        const bool visible = available && onPage;
        if (frame.isVisible() != visible)
        {
            if (!visible) frame.cancelInteraction();
            frame.setVisible(visible);
        }
    }
}

kit::KitFrame* ShellRoot::hit(float x, float y) const
{
    for (auto it = frames_.rbegin(); it != frames_.rend(); ++it)
    {
        const auto& r = (*it)->designRect();
        if ((*it)->isVisible() && !(*it)->ignoresMouseEvents() && x >= r.x && y >= r.y && x < r.x + r.w && y < r.y + r.h)
            return it->get();
    }
    return nullptr;
}

void ShellRoot::draw(visage::Canvas& canvas)
{
    Painter p(canvas, ctx_);
    const auto& t = p.theme();
    p.colour(t.bg);
    p.fill(0, 0, 1080, 720);
    p.colour(t.surface); p.fill(0, 679.5f, 1080, 40.5f);
    p.colour(t.line);
    p.fill(0, 52.5f, 1080, 1);
    p.fill(0, 679.5f, 1080, 1);
    if (info_.page == Page::Master)
    {
        p.fill(18, 391.5f, 1044, 1);
        for (float divider : { 360.0f, 720.0f })
        {
            p.fill(divider, 68, 1, 599);
            p.fill(divider, 688, 1, 22);
        }
    }
    p.glyph(Glyph::Spark, 18, 27, t.master, 19.5f);
    p.text("MASTER SPARK", 46.5f, 33, 18, t.ink, Align::Left, true);
}

void ShellRoot::setInfo(const ShellInfo& info)
{
    if (info == info_) return;
    const bool skinChanged = info.skin != info_.skin;
    if (info.page != info_.page || info.modalModel != info_.modalModel)
        for (size_t i = 0; i < frames_.size(); ++i)
            frames_[i]->cancelInteraction();
    if (info.page != info_.page) { hoverTitle_.clear(); hoverText_.clear(); }
    info_ = info;
    ctx_.skin = info.skin;
    updatePageVisibility();
    if (skinChanged)
    {
        setPalette(&ctx_.popupPalettes[info.skin == 1 ? 1 : 0]);
        redrawAll();
    }
    else for (auto& frame : frames_) frame->redraw();
    redraw();
}

void ShellRoot::setLive(const ShellLive& live)
{
    live_ = live;
    // UI-side ballistics: instant attack, ~0.5 s fall at a 15 Hz tick.
    for (size_t ch = 0; ch < 2; ++ch) meter_[ch] = std::max(meterFraction(live.peak[ch]), meter_[ch] - 0.06f);
    grDisplay_ = std::min(live.gainReductionDb, grDisplay_ * 0.7f);
    if (grDisplay_ > -0.05f) grDisplay_ = 0.0f;
    // String energy: loop peak on a -48..0 dB scale, slower release so tails read as ringing.
    for (size_t i = 0; i < 6; ++i) energy_[i] = std::max(meterFraction(live.stringPeak[i]), energy_[i] * 0.86f);
    // A host change can disable a control while the mouse is still held on it.
    for (const auto& [frame, binding] : visibilityBindings_)
        if (frame->isVisible() && !binding->enabled()) frame->cancelInteraction();
    // Value widgets read their bindings when drawn; host automation needs a repaint.
    for (auto& frame : frames_) if (frame->isVisible()) frame->redraw();
}
}
