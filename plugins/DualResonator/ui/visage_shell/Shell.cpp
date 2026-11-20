#include "Shell.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace ms::ui
{
using namespace kit;

namespace
{
constexpr float kPi = 3.14159265f;
constexpr const char* kNotes[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };

std::string noteName(int midi)
{
    if (midi < 0 || midi > 127) return "-";
    return std::string(kNotes[midi % 12]) + std::to_string(midi / 12 - 1);
}

std::string noteForHz(float hz)
{
    if (!(hz > 1.0f)) return "-";
    return noteName(static_cast<int>(std::lround(69.0 + 12.0 * std::log2(hz / 440.0))));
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

Token tagColour(const std::string& tag)
{
    if (tag == "STRINGS") return &Theme::reso;
    if (tag == "BODY") return &Theme::modal;
    if (tag == "HYBRID") return &Theme::master;
    return &Theme::ink3;
}

// ---- header pieces ------------------------------------------------------------------------------
class EngineTab final : public KitFrame
{
public:
    EngineTab(KitContext& ctx, DesignRect r, ShellRoot& root, bool modal) : KitFrame(ctx, r), root_(root), modal_(modal) {}
    void draw(visage::Canvas& canvas) override
    {
        Painter p(canvas, ctx_);
        const auto& t = p.theme();
        const bool on = root_.info().modalPage == modal_;
        const float w = rect_.w, h = rect_.h;
        if (on) { p.colour(t.cap); p.rounded(0, 0, w, h, 4); p.colour(t.line); p.border(0, 0, w, h, 4, 1.0f); }
        p.text(modal_ ? "MODALSYNTH" : "RESOCHORD", w * 0.5f, 18.0f, 11.0f, on ? t.ink : t.ink2, Align::Centre, on);
        if (on) { p.colour(modal_ ? t.modal : t.reso); p.rounded(14, h - 4, w - 28, 3, 1.5f); }
        const bool awake = modal_ ? root_.live().modalAwake : root_.live().resochordAwake;
        if (!awake && !root_.live().bypassed) p.text("SLEEP", w - 6, 10, 7.0f, t.ink3, Align::Right, true);
    }
    void mouseDown(const visage::MouseEvent& e) override
    {
        if (e.isLeftButton() && root_.callbacks().onCommand) root_.callbacks().onCommand(modal_ ? Command::ShowModal : Command::ShowResochord);
    }
    void mouseEnter(const visage::MouseEvent&) override
    {
        ctx_.hover(modal_ ? "MODALSYNTH" : "RESOCHORD", "Show this engine's page. At a Blend endpoint the idle engine sleeps to save CPU.");
    }
private:
    ShellRoot& root_;
    bool modal_;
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
        p.colour(pressed_ ? t.surface2 : t.cap);
        p.rounded(0, 0, w, h, 4);
        p.colour(hover_ ? t.ink3 : t.line);
        p.border(0, 0, w, h, 4, 1.0f);
        if (command_ == Command::Settings)
        {
            p.colour(t.ink2);
            p.ring(14, h * 0.5f, 5, 1.5f);
            p.circle(14, h * 0.5f, 1.6f);
            p.text(std::to_string(root_.info().uiScalePercent) + " %", 26, h * 0.5f + 4, 9.5f, t.ink, Align::Left, true);
        }
        else
            p.text(label_, w * 0.5f, h * 0.5f + 4, 9.5f, t.ink, Align::Centre, true);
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
        p.colour(t.screen);
        p.rounded(0, 0, w, h, 4);
        p.colour(0x0dffffff);
        for (float yy = 2; yy < h - 1; yy += 6) for (float xx = 2; xx < w - 1; xx += 6) p.circle(xx, yy, 0.6f);
        p.colour(t.screenDim);
        p.canvas().triangleLeft(9.0f * p.k(), 9.5f * p.k(), 7.0f * p.k());
        p.canvas().triangleRight((w - 16.0f) * p.k(), 9.5f * p.k(), 7.0f * p.k());
        const bool listed = info.presetIndex >= 0 && info.presetIndex < static_cast<int>(info.presets.size());
        const auto& item = listed ? info.presets[static_cast<size_t>(info.presetIndex)] : PresetItem {};
        const std::string tag = listed ? item.tag : "INIT";
        const float chipW = std::max(36.0f, p.textWidth(tag, 8.5f, true) + 14.0f);
        p.colour(withAlpha(t.*tagColour(tag), 0.9f));
        p.rounded(30, 7, chipW, 16, 3);
        p.text(tag, 30 + chipW * 0.5f, 18.5f, 8.5f, 0xffffffff, Align::Centre, true);
        p.text(listed ? item.name : info.presetName, 40 + chipW, 19.5f, 13.0f, t.screenText, Align::Left, true);
        if (listed)
            p.text((item.factory ? "factory  " : "user  ") + std::to_string(info.presetIndex + 1) + "/" + std::to_string(info.presets.size()),
                   w - 26, 19, 9.0f, t.screenDim, Align::Right);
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

// ---- master column pieces -----------------------------------------------------------------------
class BlendReadout final : public KitFrame
{
public:
    BlendReadout(KitContext& ctx, DesignRect r, Binding& blend) : KitFrame(ctx, r), blend_(blend) { setIgnoresMouseEvents(true, false); }
    void draw(visage::Canvas& canvas) override
    {
        Painter p(canvas, ctx_);
        const auto& t = p.theme();
        const float w = rect_.w, h = rect_.h, v = std::clamp(blend_.normalised(), 0.0f, 1.0f);
        p.colour(t.screen);
        p.rounded(0, 0, w, h, 4);
        p.colour(t.line);
        p.border(0, 0, w, h, 4, 1.0f);
        const auto r = std::to_string(static_cast<int>(std::lround((1.0f - v) * 100.0f)));
        const auto m = std::to_string(static_cast<int>(std::lround(v * 100.0f)));
        p.text(r, 12, h * 0.5f + 7, 20.0f, t.reso, Align::Left, true);
        const float rw = p.textWidth(r, 20.0f, true);
        p.text("/", 18 + rw, h * 0.5f + 7, 20.0f, t.screenDim, Align::Left, true);
        p.text(m, 32 + rw, h * 0.5f + 7, 20.0f, t.modal, Align::Left, true);
        p.text("R / M", w - 9, h * 0.5f + 5, 9.5f, t.master, Align::Right, true);
    }
private:
    Binding& blend_;
};

class MeterPanel final : public KitFrame
{
public:
    MeterPanel(KitContext& ctx, DesignRect r, ShellRoot& root) : KitFrame(ctx, r), root_(root) { setIgnoresMouseEvents(true, false); }
    void draw(visage::Canvas& canvas) override
    {
        Painter p(canvas, ctx_);
        const auto& t = p.theme();
        const float w = rect_.w, h = rect_.h;
        p.colour(t.screen);
        p.rounded(0, 0, w, h, 5);
        p.screenGrid(0, 0, w, h);
        p.colour(t.line);
        p.border(0, 0, w, h, 5, 1.0f);
        // Two 24-segment bars, -48..0 dBFS.
        constexpr int kSegments = 24;
        const float top = 20, bottom = h - 10, segH = (bottom - top) / kSegments;
        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < kSegments; ++i)
            {
                const bool on = static_cast<float>(i) / kSegments < root_.meterLevels()[static_cast<size_t>(ch)] - 1e-4f;
                const auto colour = i >= 21 ? t.coral : i >= 17 ? t.yellow : t.reso;
                p.colour(on ? colour : t.screenLine);
                p.rounded(24.0f + static_cast<float>(ch) * 20.0f, bottom - static_cast<float>(i + 1) * segH + 1, 14, segH - 1.8f, 1);
            }
        p.text("L", 31, 14, 7.5f, t.screenDim, Align::Centre, true);
        p.text("R", 51, 14, 7.5f, t.screenDim, Align::Centre, true);
        const std::pair<const char*, float> ticks[] { { "0", 0 }, { "-6", -6 }, { "-12", -12 }, { "-24", -24 }, { "-48", -48 } };
        for (const auto& tick : ticks)
            p.text(tick.first, 72, bottom - (tick.second + 48.0f) / 48.0f * (bottom - top) + 3, 7.5f, t.screenDim);
        // Gain reduction bar, 0..-12 dB downwards.
        p.text("GR", 108, 14, 8.0f, t.screenDim, Align::Left, true);
        p.colour(t.screenLine);
        p.rounded(112, top, 10, bottom - top, 2);
        const float gr = std::clamp(-root_.meterGr() / 12.0f, 0.0f, 1.0f);
        if (gr > 0) { p.colour(t.master); p.rounded(112, top, 10, (bottom - top) * gr, 2); }
        p.text(fixed(root_.meterGr(), 1), 132, top + 10, 8.5f, gr > 0 ? t.master : t.screenDim);
        const float level = std::max(root_.meterLevels()[0], root_.meterLevels()[1]);
        const std::string dbfs = level > 0 ? fixed(level * 48.0f - 48.0f, 1) + " dBFS" : "-inf dBFS";
        p.text(dbfs, 132, bottom - 2, 8.5f, t.screenText);
    }
private:
    ShellRoot& root_;
};

class EngineLine final : public KitFrame
{
public:
    EngineLine(KitContext& ctx, DesignRect r, ShellRoot& root) : KitFrame(ctx, r), root_(root) { setIgnoresMouseEvents(true, false); }
    void draw(visage::Canvas& canvas) override
    {
        Painter p(canvas, ctx_);
        const auto& t = p.theme();
        const auto& live = root_.live();
        p.text("ENGINES", 0, 12, 8.0f, t.ink2, Align::Left, true);
        p.colour(live.resochordAwake ? t.reso : t.ink3);
        p.circle(58, 9, 3);
        p.text(live.resochordAwake ? "R active" : "R sleep", 65, 12, 8.5f, t.ink, Align::Left, true);
        p.colour(live.modalAwake ? t.modal : t.ink3);
        p.circle(122, 9, 3);
        p.text(live.modalAwake ? "M active" : "M sleep", 129, 12, 8.5f, t.ink, Align::Left, true);
        if (live.bypassed) p.text("BYPASSED", rect_.w, 12, 8.0f, t.coral, Align::Right, true);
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
        p.colour(t.header);
        p.fill(0, 0, rect_.w, rect_.h);
        p.colour(t.line);
        p.fill(0, 0, rect_.w, 1);
        const auto accent = info.modalPage ? t.modal : t.reso;
        p.colour(accent);
        p.fill(0, 0, 4, rect_.h);
        const bool host = !info.statusTitle.empty();
        const bool hovering = !root_.hoverTitle().empty();
        const std::string title = host ? info.statusTitle : hovering ? root_.hoverTitle() : std::string("READY");
        const std::string text = host ? info.statusText : hovering ? root_.hoverText()
                                                                  : std::string("Hover a control for help. Double-click a value to type it.");
        p.text(title, 14, 17, 10.0f, host ? t.coral : t.ink, Align::Left, true);
        const float textX = 14 + p.textWidth(title, 10.0f, true) + 12, available = 810.0f - textX;
        std::string shown = text;
        if (p.textWidth(shown, 10.0f, false) > available)
        {
            // Trim at a word boundary until it fits, then mark the cut.
            while (!shown.empty() && p.textWidth(shown + "...", 10.0f, false) > available)
            {
                const auto space = shown.find_last_of(' ');
                shown.resize(space == std::string::npos ? shown.size() - 1 : space);
            }
            shown += "...";
        }
        p.text(shown, textX, 17, 10.0f, t.ink2);
        const bool note = live.lastNote >= 0;
        p.colour(note ? t.master : t.ink3);
        p.circle(830, 13, 3.5f);
        p.text(note ? "MIDI " + noteName(live.lastNote) + "  " + std::to_string(live.lastVelocity) : "MIDI  -", 840, 17, 9.5f, t.ink2);
        p.text("v" + info.version, 960, 17, 9.5f, t.ink3);
        p.text("CPU " + fixed(live.load * 100.0f, 1) + " %", rect_.w - 14, 17, 9.5f, t.ink2, Align::Right);
    }
private:
    ShellRoot& root_;
};

// Engine page area until P4/P5: live strings (Resochord) or a pointer to the JUCE page.
class PagePlaceholder final : public KitFrame
{
public:
    PagePlaceholder(KitContext& ctx, DesignRect r, ShellRoot& root) : KitFrame(ctx, r), root_(root) { setIgnoresMouseEvents(true, false); }
    void draw(visage::Canvas& canvas) override
    {
        Painter p(canvas, ctx_);
        const auto& t = p.theme();
        const bool modal = root_.info().modalPage;
        const float w = rect_.w, h = rect_.h;
        p.colour(t.screen);
        p.rounded(0, 0, w, h, 5);
        p.screenGrid(0, 0, w, h);
        p.colour(t.line);
        p.border(0, 0, w, h, 5, 1.0f);
        p.text(modal ? "MODES" : "STRINGS", 14, 22, 10.0f, t.screenText, Align::Left, true);
        p.text(modal ? "ModalSynth page arrives in P5. Settings > Renderer > JUCE edits it meanwhile."
                     : "Resochord page arrives in P4. Settings > Renderer > JUCE edits it meanwhile.",
               w - 14, 22, 9.0f, t.screenDim, Align::Right);
        if (modal) return;
        const auto& live = root_.live();
        const float x0 = 128, x1 = w - 60;
        for (int i = 0; i < 6; ++i)
        {
            const float y = 70.0f + static_cast<float>(i) * 80.0f;
            const bool on = live.stringOn[static_cast<size_t>(i)];
            const float hz = live.stringHz[static_cast<size_t>(i)];
            p.colour(on ? t.reso : t.screenLine);
            p.circle(20, y, 4);
            p.text(std::to_string(i + 1), 34, y + 4, 9.0f, t.screenDim, Align::Left, true);
            p.text(noteForHz(hz), 48, y + 5, 13.0f, on ? t.screenText : t.screenDim, Align::Left, true);
            p.text(fixed(hz, 1), x0 - 10, y + 4, 9.0f, t.screenDim, Align::Right);
            std::vector<float> pts;
            const int halfWaves = 2 + i;
            for (int s = 0; s <= 120; ++s)
            {
                const float u = static_cast<float>(s) / 120.0f;
                pts.push_back(x0 + (x1 - x0) * u);
                pts.push_back(y - (on ? 9.0f : 0.0f) * std::sin(kPi * u) * std::sin(kPi * static_cast<float>(halfWaves) * u));
            }
            p.polyline(pts, 1.5f, on ? t.reso : t.screenLine, on);
        }
    }
private:
    ShellRoot& root_;
};

// Output scope inside the master column.
class Scope final : public KitFrame
{
public:
    Scope(KitContext& ctx, DesignRect r, ShellRoot& root) : KitFrame(ctx, r), root_(root) { setIgnoresMouseEvents(true, false); }
    void draw(visage::Canvas& canvas) override
    {
        Painter p(canvas, ctx_);
        const auto& t = p.theme();
        const float w = rect_.w, h = rect_.h;
        p.colour(t.screen);
        p.rounded(0, 0, w, h, 5);
        p.screenGrid(0, 0, w, h);
        p.colour(t.line);
        p.border(0, 0, w, h, 5, 1.0f);
        p.text("OUT", 6, 12, 8.0f, t.screenDim, Align::Left, true);
        const auto& scope = root_.live().scope;
        if (scope.size() < 2) return;
        std::vector<float> pts;
        const float mid = h * 0.5f + 4, amp = h * 0.42f;
        for (size_t i = 0; i < scope.size(); ++i)
        {
            pts.push_back(4.0f + (w - 8.0f) * static_cast<float>(i) / static_cast<float>(scope.size() - 1));
            pts.push_back(mid - std::clamp(scope[i], -1.0f, 1.0f) * amp);
        }
        p.polyline(pts, 1.4f, t.reso, true);
    }
private:
    ShellRoot& root_;
};
}

// ---- root ---------------------------------------------------------------------------------------
ShellRoot::ShellRoot(KitContext& ctx, ShellBindings bindings, ShellCallbacks callbacks)
    : ctx_(ctx), bindings_(bindings), callbacks_(std::move(callbacks))
{
    ctx_.onHover = [this](const std::string& title, const std::string& help)
    {
        hoverTitle_ = title;
        hoverText_ = help;
        if (statusBar_) statusBar_->redraw();
    };
    const auto G = Page::Global;
    add<EngineTab>(G, DesignRect { 232, 9, 118, 28 }, *this, false);
    add<EngineTab>(G, DesignRect { 356, 9, 118, 28 }, *this, true);
    add<PresetBrowser>(G, DesignRect { 498, 8, 330, 30 }, *this);
    add<HeaderButton>(G, DesignRect { 842, 10, 46, 26 }, *this, "LOAD", Command::Load, "Load a .resonator sound preset. The appearance is kept.");
    add<HeaderButton>(G, DesignRect { 894, 10, 46, 26 }, *this, "SAVE", Command::Save, "Save the sound as a .resonator preset.");
    add<HeaderButton>(G, DesignRect { 946, 10, 46, 26 }, *this, "CLEAR", Command::Clear,
                      "Clears resonator tails and MIDI state to cut infinite sustains. Parameters are not changed.");
    add<HeaderButton>(G, DesignRect { 998, 10, 70, 26 }, *this, "SETTINGS", Command::Settings, "Skin, UI scale and renderer for this instance.");

    addResochordPage(*this);
    add<PagePlaceholder>(Page::Modal, DesignRect { 12, 56, 830, 632 }, *this);

    // MASTER column (x 850..1068).
    add<Module>(G, DesignRect { 850, 56, 218, 632 }, "MASTER", "M", &Theme::master, Glyph::Spark);
    if (bindings_.blend)
    {
        KnobSpec blend;
        blend.diameter = 84;
        blend.accent = &Theme::reso;
        blend.gradientTo = &Theme::modal;
        blend.trackWidth = 6;
        blend.bigLabel = true;
        blend.showValue = false;
        add<Knob>(G, 959.0f, 152.0f, blend, *bindings_.blend);
        add<BlendReadout>(G, DesignRect { 884, 226, 150, 30 }, *bindings_.blend);
    }
    add<Scope>(G, DesignRect { 862, 266, 194, 64 }, *this);
    if (bindings_.mix)
    {
        KnobSpec mix; mix.accent = &Theme::master; mix.dot = &Theme::master;
        add<Knob>(G, 910.0f, 380.0f, mix, *bindings_.mix);
    }
    if (bindings_.output)
    {
        KnobSpec out; out.accent = &Theme::master; out.dot = &Theme::master; out.bipolar = true;
        add<Knob>(G, 1008.0f, 380.0f, out, *bindings_.output);
    }
    add<MeterPanel>(G, DesignRect { 862, 446, 194, 140 }, *this);
    if (bindings_.limiter) add<Toggle>(G, DesignRect { 864, 598, 90, 20 }, *bindings_.limiter, &Theme::master);
    if (bindings_.bypass) add<Toggle>(G, DesignRect { 962, 598, 92, 20 }, *bindings_.bypass, &Theme::coral);
    add<EngineLine>(G, DesignRect { 864, 640, 190, 18 }, *this);
    statusBar_ = &add<StatusBar>(G, DesignRect { 0, 694, 1080, 26 }, *this);
}

ShellRoot::~ShellRoot()
{
    ctx_.onHover = nullptr;
    for (auto& frame : frames_) removeChild(frame.get());
}

void ShellRoot::resized()
{
    ctx_.k = width() / static_cast<float>(kDesignWidth);
    for (auto& frame : frames_) frame->layout();
}

void ShellRoot::updatePageVisibility()
{
    for (size_t i = 0; i < frames_.size(); ++i)
    {
        const bool visible = pages_[i] == Page::Global || (pages_[i] == Page::Modal) == info_.modalPage;
        if (frames_[i]->isVisible() != visible) frames_[i]->setVisible(visible);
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
    p.dotGrid(0, 50, 1080, 644);
    // Header bar with the MI hatch strip and the spark mark.
    p.colour(t.header);
    p.fill(0, 0, 1080, 46);
    p.colour(t.line);
    p.fill(0, 46, 1080, 1);
    p.hatch(0, 47, 1080, 4);
    p.colour(t.master);
    p.ring(24, 23, 6.5f, 1.8f);
    for (int i = 0; i < 8; ++i)
    {
        const float a = static_cast<float>(i) * kPi / 4.0f, r0 = 9.0f, r1 = i % 2 ? 11.0f : 13.0f;
        p.segment(24 + r0 * std::sin(a), 23 - r0 * std::cos(a), 24 + r1 * std::sin(a), 23 - r1 * std::cos(a), 1.4f);
    }
    p.text("MASTER SPARK", 44, 28, 15.0f, t.ink, Align::Left, true);
    p.text("excillex", 166, 28, 9.5f, t.ink2);
}

void ShellRoot::setInfo(const ShellInfo& info)
{
    if (info == info_) return;
    const bool skinChanged = info.skin != info_.skin;
    info_ = info;
    ctx_.skin = info.skin;
    updatePageVisibility();
    if (skinChanged) redrawAll();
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
    // Value widgets read their bindings when drawn; host automation needs a repaint.
    for (auto& frame : frames_) if (frame->isVisible()) frame->redraw();
}
}
