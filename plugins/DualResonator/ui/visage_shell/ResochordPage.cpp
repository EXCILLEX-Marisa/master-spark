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
constexpr float kX = 18, kY = 64;
constexpr float kWaveX0 = 170, kWaveX1 = 597;
constexpr float kLevelX = 665, kLevelW = 54;

std::string stringId(int string, const char* field) { return "reso_c" + std::to_string(string + 1) + field; }
std::string detuneId(int string) { return "reso_det" + std::to_string(string + 1); }

int midiForHz(float hz) { return hz > 1.0f ? static_cast<int>(std::lround(69.0 + 12.0 * std::log2(hz / 440.0))) : -1; }

std::string fixed(float v, int decimals)
{
    char buffer[32];
    std::snprintf(buffer, sizeof(buffer), "%.*f", decimals, static_cast<double>(v));
    return buffer;
}

float rowY(int string) { return kY + 46.0f + static_cast<float>(string) * 30.0f; }

// Forwards to the binding of the currently selected string. The target is latched at begin() so a
// selection change mid-drag can never split one gesture across two parameters.
class SelectedString final : public Binding
{
public:
    SelectedString(ShellRoot& root, std::string field, std::string label) : root_(root), field_(std::move(field)), label_(std::move(label)) {}
    float normalised() const override { auto* b = target(); return b ? b->normalised() : 0.0f; }
    std::optional<float> zeroPosition() const override { const auto* b = target(); return b ? b->zeroPosition() : std::nullopt; }
    std::string label() const override { return label_; }
    std::string valueText() const override { auto* b = target(); return b ? b->valueText() : std::string(); }
    std::string secondaryText() const override
    {
        const int s = root_.info().selectedString;
        const int midi = midiForHz(root_.live().stringHz[static_cast<size_t>(s)]);
        return field_ == "Freq" ? midiNoteName(midi) : std::string();
    }
    std::string help() const override { auto* b = target(); return b ? b->help() : std::string(); }
    bool enabled() const override { auto* b = latched_ ? latched_ : target(); return b && b->enabled(); }
    bool inputError() const override { auto* b = target(); return b && b->inputError(); }
    void begin() override { latched_ = target(); if (latched_) latched_->begin(); }
    void set(float v) override { if (latched_) latched_->set(v); }
    void end() override { if (latched_) latched_->end(); latched_ = nullptr; }
    void reset() override { if (auto* b = target()) b->reset(); }
    void requestTextEdit(DesignRect r) override { if (auto* b = target()) b->requestTextEdit(r); }
private:
    Binding* target() const
    {
        const int s = root_.info().selectedString;
        return root_.binding(field_ == "det" ? detuneId(s) : stringId(s, field_.c_str()));
    }
    ShellRoot& root_;
    std::string field_, label_;
    Binding* latched_ = nullptr;
};

// String selector 1..6 (navigation, not a parameter).
class StringSelection final : public Binding
{
public:
    explicit StringSelection(ShellRoot& root) : root_(root) {}
    float normalised() const override { return 0; }
    std::string label() const override { return "STRING"; }
    std::string valueText() const override { return {}; }
    std::string help() const override { return "Choose which string the inspector edits. Selection never changes the sound."; }
    void begin() override {}
    void set(float) override {}
    void end() override {}
    void reset() override {}
    std::vector<std::string> choices() const override { return { "1", "2", "3", "4", "5", "6" }; }
    int choiceIndex() const override { return root_.info().selectedString; }
    void selectChoice(int index) override { if (root_.callbacks().onSelectString) root_.callbacks().onSelectString(index); }
private:
    ShellRoot& root_;
};

class ModelSelection final : public Binding
{
public:
    ModelSelection(Binding& morph, Binding& classic, Binding& extension)
        : morph_(morph), classic_(classic), extension_(extension) {}
    float normalised() const override { return morph_.normalised(); }
    std::string label() const override { return "String model"; }
    std::string valueText() const override
    {
        if (extension_.choiceIndex() == 1) return "Coupled Strings";
        return classic_.normalised() > 0.5f ? "Classic Dispersion" : morph_.valueText();
    }
    std::string help() const override { return "Coupled Strings uses a bridge to exchange energy with a second string a fifth above. The slider morphs the first three models."; }
    bool enabled() const override { return classic_.enabled(); }
    bool inputError() const override { return morph_.inputError(); }
    void begin() override { morph_.begin(); }
    void set(float value) override { morph_.set(value); selectExtra(-1); }
    void end() override { morph_.end(); }
    void reset() override { selectChoice(0); }
    void requestTextEdit(DesignRect rect) override { morph_.requestTextEdit(rect); }
    std::vector<std::string> choices() const override { return { "Harmonic", "Negative", "Dispersion", "Classic", "Coupled" }; }
    int choiceIndex() const override
    {
        if (extension_.choiceIndex() == 1) return 4;
        if (classic_.normalised() > 0.5f) return 3;
        const float position = morph_.normalised() * 2.0f;
        const auto nearest = std::lround(position);
        return std::abs(position - static_cast<float>(nearest)) < 0.005f ? static_cast<int>(nearest) : -1;
    }
    void selectChoice(int index) override
    {
        if (index < 3)
        {
            morph_.begin(); morph_.set(0.5f * static_cast<float>(index)); morph_.end();
        }
        selectExtra(index);
    }
private:
    void selectExtra(int model)
    {
        if (model == 4 && extension_.choiceIndex() != 1) extension_.selectChoice(1);
        setClassic(model == 3);
        if (model != 4 && extension_.choiceIndex() != 0) extension_.selectChoice(0);
    }
    void setClassic(bool selected)
    {
        const float nextClassic = selected ? 1.0f : 0.0f;
        if (classic_.normalised() == nextClassic) return;
        classic_.begin(); classic_.set(nextClassic); classic_.end();
    }
    Binding& morph_;
    Binding& classic_;
    Binding& extension_;
};

// ---- strings screen -------------------------------------------------------------------------
class StringsScreen final : public KitFrame
{
public:
    StringsScreen(KitContext& ctx, DesignRect r, ShellRoot& root) : KitFrame(ctx, r), root_(root) { setIgnoresMouseEvents(true, false); }
    void draw(visage::Canvas& canvas) override
    {
        Painter p(canvas, ctx_);
        const auto& t = p.theme();
        const auto& info = root_.info();
        const auto& live = root_.live();
        const float w = rect_.w;
        p.glyph(Glyph::Strings, 1, 9, t.reso);
        p.text("String field", 23, 14, 13, t.ink, Align::Left, true);
        p.text("Peak envelope", w, 14, 10, t.ink2, Align::Right);
        // Pickup position line (handle frame sits on top).
        if (auto* pickup = root_.binding("reso_outputPosition"))
        {
            const float px = kWaveX0 - kX + (kWaveX1 - kWaveX0) * std::clamp(pickup->normalised(), 0.0f, 1.0f);
            p.colour(t.master);
            for (float y = 34; y < 209; y += 7) p.segment(px, y, px, y + 3, 1.0f, false);
        }
        // Two-octave keyboard (C4..B5): string notes filled, scale dots, root marker.
        const float kx = kWaveX0 - kX, kw = (kWaveX1 - kWaveX0) / 14.0f, ky = 219;
        p.text("C4 - B5", 7, ky + 13, 9.0f, t.screenDim);
        std::array<bool, 24> stringKey {};
        for (int s = 0; s < 6; ++s)
        {
            int midi = midiForHz(live.stringHz[static_cast<size_t>(s)]);
            if (midi < 0 || !live.stringOn[static_cast<size_t>(s)]) continue;
            while (midi < 60) midi += 12;
            while (midi > 83) midi -= 12;
            stringKey[static_cast<size_t>(midi - 60)] = true;
        }
        const int whites[] { 0, 2, 4, 5, 7, 9, 11 };
        for (int o = 0; o < 2; ++o)
            for (int i = 0; i < 7; ++i)
            {
                const int pc = whites[i], semi = o * 12 + pc;
                const float x = kx + static_cast<float>(o * 7 + i) * kw;
                p.colour(stringKey[static_cast<size_t>(semi)] ? t.reso : t.screen2);
                p.rounded(x, ky, kw - 1.5f, 20, 2);
                p.colour(t.screenLine);
                p.border(x, ky, kw - 1.5f, 20, 2, 1.0f);
                if (info.showRoot && pc == info.rootPitchClass) { p.colour(t.master); p.circle(x + kw * 0.5f, ky + 15, 2.5f); }
                else if (info.showScale && info.scaleMask[static_cast<size_t>(pc)] && !stringKey[static_cast<size_t>(semi)])
                { p.colour(t.screenDim); p.circle(x + kw * 0.5f, ky + 15, 1.6f); }
            }
        const std::pair<int, int> blacks[] { { 1, 0 }, { 3, 1 }, { 6, 3 }, { 8, 4 }, { 10, 5 } };
        for (int o = 0; o < 2; ++o)
            for (const auto& [pc, i] : blacks)
            {
                const int semi = o * 12 + pc;
                const float x = kx + static_cast<float>(o * 7 + i + 1) * kw - kw * 0.3f;
                p.colour(stringKey[static_cast<size_t>(semi)] ? t.reso : t.track);
                p.rounded(x, ky, kw * 0.6f, 12, 1.5f);
                if (info.showRoot && pc == info.rootPitchClass) { p.colour(t.master); p.circle(x + kw * 0.3f, ky + 8, 2.0f); }
                else if (info.showScale && info.scaleMask[static_cast<size_t>(pc)] && !stringKey[static_cast<size_t>(semi)])
                { p.colour(t.screenDim); p.circle(x + kw * 0.3f, ky + 8, 1.4f); }
            }
    }
private:
    ShellRoot& root_;
};

// One string row: On LED (click), label, energy wave (click selects), detune, level bar (drag).
class StringRow final : public KitFrame
{
public:
    StringRow(KitContext& ctx, ShellRoot& root, int string)
        : KitFrame(ctx, { kX, rowY(string) - 12, 732, 27 }), root_(root), string_(string) {}
    void draw(visage::Canvas& canvas) override
    {
        Painter p(canvas, ctx_);
        const auto& t = p.theme();
        const auto& live = root_.live();
        const bool selected = root_.info().selectedString == string_;
        const bool on = live.stringOn[static_cast<size_t>(string_)];
        const float cy = 13;
        if (selected) { p.colour(withAlpha(t.reso, 0.12f)); p.fill(0, 0, rect_.w, rect_.h); p.colour(t.coral); p.fill(0, 0, 2, rect_.h); }
        p.colour(on ? t.reso : t.ink2);
        if (on) p.fill(4, cy - 4, 9, 9);
        else p.border(4.5f, cy - 3.5f, 8, 8, 0, 1);
        const float hz = live.stringHz[static_cast<size_t>(string_)];
        p.text(std::to_string(string_ + 1), 28, cy + 5, 9.0f, t.screenDim, Align::Left, true);
        p.text(midiNoteName(midiForHz(hz)), 45, cy + 5, 12.0f, on ? t.screenText : t.screenDim, Align::Left, true);
        p.number(hz > 0 ? fixed(hz, 1) : "—", 131, cy + 5, 10.0f, t.screenDim, Align::Right);
        // Energy wave: amplitude from the measured loop peak, half-wave count from the pitch.
        const float x0 = kWaveX0 - rect_.x, x1 = kWaveX1 - rect_.x;
        const float amp = on ? 12.0f * root_.stringEnergy(string_) : 0.0f;
        const int halfWaves = std::clamp(static_cast<int>(std::lround(std::log2(std::max(hz, 20.0f) / 110.0f) * 2.0f)), 1, 12);
        std::vector<float> pts;
        for (int s = 0; s <= 120; ++s)
        {
            const float u = static_cast<float>(s) / 120.0f;
            pts.push_back(x0 + (x1 - x0) * u);
            pts.push_back(cy + 1 - amp * std::sin(kPi * u) * std::sin(kPi * static_cast<float>(halfWaves) * u));
        }
        p.colour(t.screenDim);
        p.circle(x0, cy + 1, 2);
        p.circle(x1, cy + 1, 2);
        p.polyline(pts, on ? 1.4f : 1.0f, on ? t.reso : t.track);
        if (auto* pickup = root_.binding("reso_outputPosition"))
        {
            p.colour(on ? t.coral : t.track);
            p.circle(x0 + (x1 - x0) * pickup->normalised(), cy + 1, 2.2f);
        }
        if (auto* det = root_.binding(detuneId(string_))) p.number(det->valueText(), x1 + 12, cy + 5, 8.5f, t.screenDim);
        if (auto* level = root_.binding(stringId(string_, "Lv")))
        {
            const float bx = kLevelX - rect_.x, v = std::clamp(level->normalised(), 0.0f, 1.0f);
            p.colour(t.screenLine);
            p.fill(bx, cy, kLevelW, 3);
            p.colour(on ? t.reso : withAlpha(t.screenDim, 0.5f));
            p.fill(bx, cy, kLevelW * v, 3);
            p.colour(t.screenText);
            p.fill(bx + kLevelW * v - 0.75f, cy - 3, 1.5f, 9);
            p.number(level->valueText(), rect_.w - 4, cy + 5, 9.0f, t.screenDim, Align::Right);
        }
    }
    void mouseDown(const visage::MouseEvent& e) override
    {
        if (!e.isLeftButton()) return;
        const float x = designX(e) + rect_.x;
        if (x < kX + 30)   // On LED
        {
            if (auto* on = root_.binding(stringId(string_, "On")); on && on->enabled())
            {
                on->begin();
                on->set(on->normalised() >= 0.5f ? 0.0f : 1.0f);
                on->end();
            }
            return;
        }
        if (x >= kLevelX - 6 && x <= kLevelX + kLevelW + 6)   // level bar
        {
            auto* level = root_.binding(stringId(string_, "Lv"));
            if (level == nullptr || !level->enabled()) return;
            if (e.repeatClickCount() >= 2) { level->reset(); return; }
            dragging_ = level;
            level->begin();
            dragStartX_ = x;
            dragStartValue_ = level->normalised();
            if (!e.isShiftDown()) level->set(std::clamp((x - kLevelX) / kLevelW, 0.0f, 1.0f));
            redraw();
            return;
        }
        if (root_.callbacks().onSelectString) root_.callbacks().onSelectString(string_);
    }
    void mouseDrag(const visage::MouseEvent& e) override
    {
        if (!dragging_) return;
        const float x = designX(e) + rect_.x;
        const float v = e.isShiftDown() ? dragStartValue_ + (x - dragStartX_) / (10 * kLevelW) : (x - kLevelX) / kLevelW;
        dragging_->set(std::clamp(v, 0.0f, 1.0f));
        redraw();
    }
    void mouseUp(const visage::MouseEvent&) override { cancelInteraction(); }
    void cancelInteraction() override
    {
        if (dragging_) dragging_->end();
        dragging_ = nullptr;
    }
    void mouseEnter(const visage::MouseEvent&) override
    {
        if (auto* level = root_.binding(stringId(string_, "Lv")))
            ctx_.hover("STRING " + std::to_string(string_ + 1), "LED: on/off. Bar: level (double-click resets). Row: select for the inspector. " + level->help());
    }
private:
    ShellRoot& root_;
    int string_;
    float dragStartX_ = 0, dragStartValue_ = 0;
    Binding* dragging_ = nullptr;
};

// Pickup handle along the top of the strings screen.
class PickupHandle final : public KitFrame
{
public:
    PickupHandle(KitContext& ctx, ShellRoot& root) : KitFrame(ctx, { kWaveX0 - 8, kY + 15, kWaveX1 - kWaveX0 + 16, 24 }), root_(root) {}
    void draw(visage::Canvas& canvas) override
    {
        auto* b = root_.binding("reso_outputPosition");
        if (!b) return;
        Painter p(canvas, ctx_);
        const float x = 8 + (rect_.w - 16) * std::clamp(b->normalised(), 0.0f, 1.0f);
        p.colour(p.theme().coral);
        const float k = p.k();
        p.canvas().triangle((x - 5) * k, 3 * k, (x + 5) * k, 3 * k, x * k, 11 * k);
        p.text("pickup " + b->valueText(), x + 10, 12, 8.5f, p.theme().master);
    }
    void mouseDown(const visage::MouseEvent& e) override
    {
        auto* b = root_.binding("reso_outputPosition");
        if (!b || !b->enabled() || !e.isLeftButton()) return;
        if (e.repeatClickCount() >= 2) { b->reset(); return; }
        dragging_ = b;
        startX_ = designX(e);
        startValue_ = b->normalised();
        b->begin();
        if (!e.isShiftDown()) b->set(valueAt(e));
    }
    void mouseDrag(const visage::MouseEvent& e) override
    {
        if (!dragging_) return;
        const float v = e.isShiftDown() ? startValue_ + (designX(e) - startX_) / (10 * (rect_.w - 16)) : valueAt(e);
        dragging_->set(std::clamp(v, 0.0f, 1.0f));
        redraw();
    }
    void mouseUp(const visage::MouseEvent&) override { cancelInteraction(); }
    void cancelInteraction() override { if (dragging_) dragging_->end(); dragging_ = nullptr; }
    void mouseEnter(const visage::MouseEvent&) override
    {
        if (auto* b = root_.binding("reso_outputPosition")) ctx_.hover("PICKUP", b->help());
    }
private:
    float valueAt(const visage::MouseEvent& e) const { return std::clamp((designX(e) - 8) / (rect_.w - 16), 0.0f, 1.0f); }
    ShellRoot& root_;
    float startX_ = 0, startValue_ = 0;
    Binding* dragging_ = nullptr;
};

// ---- helpers for the lower modules ------------------------------------------------------------
float value(ShellRoot& root, const char* id) { auto* b = root.binding(id); return b ? b->normalised() : 0.0f; }

Screen& addScreen(ShellRoot& root, DesignRect r) { return root.add<Screen>(Page::Resochord, r); }
}

void drawFifths(Painter& p, const ShellRoot& root, float x, float y, float r, bool indicateSelection)
{
    const auto& t = p.theme();
    const auto& info = root.info();
    const auto& live = root.live();
    constexpr const char* names[] { "C", "G", "D", "A", "E", "B", "F#", "Db", "Ab", "Eb", "Bb", "F" };
    std::array<bool, 12> active {}, muted {};
    int selected = -1;
    for (size_t i = 0; i < live.stringHz.size(); ++i)
    {
        const int midi = midiForHz(live.stringHz[i]);
        if (midi < 0 || midi > 127) continue;
        const int fifth = (7 * midi) % 12;
        (live.stringOn[i] ? active : muted)[static_cast<size_t>(fifth)] = true;
        if (indicateSelection && static_cast<int>(i) == info.selectedString) selected = fifth;
    }
    p.colour(t.track); p.ring(x, y, r, 1);
    p.colour(t.line); p.ring(x, y, r * 0.65f, 1); p.ring(x, y, r * 0.32f, 1);
    p.segment(x - 4, y, x + 4, y, 1, false); p.segment(x, y - 4, x, y + 4, 1, false);
    const auto point = [=](int fifth, float radius)
    {
        const float a = static_cast<float>(fifth) * kPi / 6;
        return std::pair { x + radius * std::sin(a), y - radius * std::cos(a) };
    };
    for (int i = 0; i < 60; ++i)
    {
        const float angle = static_cast<float>(i) * kPi / 30.0f;
        const float inner = r + 3, outer = r + (i % 5 == 0 ? 6.5f : 4.6f);
        p.colour(i % 5 == 0 ? t.track : t.line);
        p.segment(x + inner * std::sin(angle), y - inner * std::cos(angle),
                  x + outer * std::sin(angle), y - outer * std::cos(angle), 0.7f, false);
    }
    std::vector<float> points;
    for (int k = 0; k < 12; ++k)
        if (active[static_cast<size_t>(k)])
        {
            const auto [px, py] = point(k, r);
            points.push_back(px); points.push_back(py);
        }
    if (points.size() >= 6)
    {
        const float firstX = points[0], firstY = points[1];
        points.push_back(firstX); points.push_back(firstY);
    }
    if (points.size() >= 4) p.polyline(points, 1.35f, t.reso);
    for (int k = 0; k < 12; ++k)
    {
        const auto [px, py] = point(k, r);
        const auto [lx, ly] = point(k, r + 20);
        const bool tonic = info.showRoot && k == (7 * info.rootPitchClass) % 12;
        const bool on = active[static_cast<size_t>(k)];
        const bool off = muted[static_cast<size_t>(k)];
        const bool inScale = info.showScale && info.scaleMask[static_cast<size_t>((7 * k) % 12)];
        p.colour(tonic ? t.coral : on ? t.reso : t.ink2);
        if (tonic || on) p.circle(px, py, tonic ? 5 : 3.4f);
        else if (off) p.border(px - 2.8f, py - 2.8f, 5.6f, 5.6f, 0, 1);
        else p.ring(px, py, inScale ? 3.2f : 2.0f, 1);
        if (off && on) p.border(px + 4, py + 4, 3, 3, 0, 1);
        if (k == selected) { p.colour(t.coral); p.ring(px, py, 7, 1.5f); }
        p.text(names[k], lx, ly + 4, 11, tonic || on ? t.ink : t.ink2, Align::Centre, tonic || on);
    }
}

void addResochordPage(ShellRoot& root)
{
    const auto R = Page::Resochord;
    const auto accent = &Theme::reso;
    const auto dial = [&root, R, accent](const char* id, float x, float y, float w, ControlFace face = ControlFace::Arc, int stations = 0)
    {
        root.addBound<Knob>(R, id, { x, y, w, face == ControlFace::Arc ? 62.0f : 47.0f }, accent, face, stations);
    };
    root.add<StringsScreen>(R, DesignRect { kX, kY, 732, 248 }, root);
    for (int s = 0; s < 6; ++s) root.add<StringRow>(R, root, s);
    root.add<PickupHandle>(R, root);
    addScreen(root, { 768, 64, 294, 255 }).content = [&root](Painter& p, float w, float)
    {
        const auto& t = p.theme();
        p.colour(t.line); p.fill(0, 5, 1, 237);
        p.glyph(Glyph::Harmony, 17, 9, t.reso);
        p.text("Harmony / Fifths", 39, 14, 13, t.ink, Align::Left, true);
        drawFifths(p, root, w * 0.5f + 9, 116, 73.5f, true);
        const auto* scale = root.binding("reso_scType");
        const auto* mode = root.binding("reso_scMode");
        const auto label = [](const Binding* b)
        {
            if (b == nullptr) return std::string();
            const auto items = b->choices();
            const auto index = b->choiceIndex();
            return index >= 0 && static_cast<size_t>(index) < items.size() ? items[static_cast<size_t>(index)] : b->valueText();
        };
        const std::string context = label(root.info().showRoot ? scale : mode);
        p.text(context, w * 0.5f + 9, 229, 12, t.ink, Align::Centre);
        p.text("Nearest semitone", w * 0.5f + 9, 245, 10, t.ink2, Align::Centre);
    };

    root.add<Module>(R, DesignRect { 20, 326, 489, 129 }, "Pitch", accent, Glyph::Pitch);
    root.addBound<Segmented>(R, "reso_scMode", { 20, 358, 359, 25 }, accent);
    root.addBound<Dropdown>(R, "reso_scRoot", { 20, 409, 75, 20 }, accent);
    root.addBound<Dropdown>(R, "reso_scType", { 109, 409, 142, 20 }, accent);
    dial("reso_detuneSens", 266, 386, 102);
    root.addBound<Toggle>(R, "reso_combLink", { 400, 391, 74, 24 }, accent);
    root.addBound<Toggle>(R, "reso_stringLoop", { 400, 416, 74, 24 }, accent);

    auto& inspector = root.add<Module>(R, DesignRect { 537, 326, 146, 129 }, "String", accent, Glyph::Strings);
    inspector.titleProvider = [&root] { return "String " + std::to_string(root.info().selectedString + 1); };
    addScreen(root, { 690, 358, 372, 13 }).content = [&root](Painter& p, float w, float)
    {
        if (root.info().linked && root.info().selectedString > 0)
            p.text("Linked to string 1", w, 10, 9, p.theme().ink2, Align::Right);
    };
    auto& selector = root.own(std::make_unique<StringSelection>(root));
    root.add<Segmented>(R, DesignRect { 690, 331, 372, 24 }, selector, accent);
    auto& freq = root.own(std::make_unique<SelectedString>(root, "Freq", "Frequency"));
    root.add<Readout>(R, DesignRect { 537, 368, 137, 42 }, freq, accent, 25.0f);
    root.add<FineSlider>(R, DesignRect { 567, 418, 113, 22 }, freq, accent);
    addScreen(root, { 537, 421, 29, 14 }).content = [](Painter& p, float, float) { p.text("Fine", 0, 11, 10, p.theme().ink2); };
    root.add<Knob>(R, DesignRect { 697, 372, 108, 66 }, root.own(std::make_unique<SelectedString>(root, "Fb", "Feedback")), accent);
    root.add<Knob>(R, DesignRect { 817, 372, 106, 66 }, root.own(std::make_unique<SelectedString>(root, "Damp", "Damping")), accent);
    root.add<Knob>(R, DesignRect { 932, 372, 115, 66 }, root.own(std::make_unique<SelectedString>(root, "det", "Detune")), accent);

    addScreen(root, { 18, 322, 1044, 344 }).content = [](Painter& p, float w, float h)
    {
        p.colour(p.theme().line);
        p.fill(0, 0, w, 1);
        p.fill(501, 12, 1, 116); p.fill(0, 139, w, 1);
        for (float x : { 252.0f, 522.0f, 792.0f }) p.fill(x, 151, 1, h - 151);
    };
    root.add<Module>(R, DesignRect { 20, 467, 240, 198 }, "Model", accent, Glyph::Model);
    root.add<Module>(R, DesignRect { 288, 467, 240, 198 }, "Excite", accent, Glyph::Excite);
    root.add<Module>(R, DesignRect { 558, 467, 240, 198 }, "Tone", accent, Glyph::Tone);
    root.add<Module>(R, DesignRect { 828, 467, 234, 198 }, "Space", accent, Glyph::Space);

    auto* morph = root.binding("reso_combMode");
    auto* classic = root.binding("reso_classicDispersion");
    auto* extension = root.binding("reso_modelExtension");
    if (morph && classic && extension)
    {
        auto& models = root.own(std::make_unique<ModelSelection>(*morph, *classic, *extension));
        root.add<Segmented>(R, DesignRect { 22, 550, 236, 28 }, models, accent);
        root.add<Knob>(R, DesignRect { 23, 590, 230, 47 }, models, accent, ControlFace::Morph, 3);
    }
    addScreen(root, { 22, 491, 236, 54 }).content = [&root](Painter& p, float, float h)
    {
        const auto& t = p.theme();
        const bool coupled = value(root, "reso_modelExtension") > 0.5f;
        const bool classicActive = !coupled && value(root, "reso_classicDispersion") > 0.5f;
        const float position = value(root, "reso_combMode") * 2.0f;
        static constexpr float previews[5][10] { { 1, 2, 3, 4, 5, 6, 7, 8 }, { 1, 3, 5, 7 },
            { 1, 2.3f, 3.9f, 5.8f, 8.1f }, { 1, 2.03f, 3.1f, 4.19f, 5.31f, 6.45f, 7.61f },
            { 1, 1.5f, 2, 2.96f, 3.05f, 4, 4.5f, 5, 6, 7.5f } };
        for (int i = 0; i < 5; ++i)
        {
            const float weight = i == 4 ? static_cast<float>(coupled) : i == 3 ? static_cast<float>(classicActive)
                : coupled || classicActive ? 0.0f : std::max(0.0f, 1.0f - std::abs(position - static_cast<float>(i)));
            const float bx = 4.0f + static_cast<float>(i) * 47.2f;
            p.colour(withAlpha(t.reso, 0.35f + 0.65f * weight));
            for (float r : previews[i])
            {
                if (r == 0.0f) break;
                const float x = bx + 3.0f + std::log2(r) / 3.1f * 36.0f;
                p.segment(x, h - 6, x, h - 6 - 34.0f / std::sqrt(r), 1.6f, false);
            }
        }
    };

    dial("reso_strike", 291, 537, 111);
    dial("reso_exciteAir", 407, 537, 111);
    dial("reso_bow", 291, 605, 111);
    dial("reso_bowPressure", 407, 605, 111);
    addScreen(root, { 288, 491, 238, 43 }).content = [&root](Painter& p, float w, float h)
    {
        const auto& t = p.theme();
        // Strike: ~8 ms burst scaled by Strike; Bow: sustained level following input, scaled by Bow x Pressure.
        const float strike = value(root, "reso_strike"), bow = value(root, "reso_bow"), pressure = value(root, "reso_bowPressure");
        std::vector<float> s, b;
        for (int i = 0; i <= 60; ++i)
        {
            const float u = static_cast<float>(i) / 60.0f;
            const float burst = u < 0.06f ? u / 0.06f : std::exp(-(u - 0.06f) * 5.0f);
            s.push_back(6 + u * (w - 12)); s.push_back(h - 12 - burst * 27.0f * strike);
            b.push_back(6 + u * (w - 12)); b.push_back(h - 12 - 22.0f * bow * (0.4f + 0.6f * pressure) * (1.0f - std::exp(-u * 4.0f)));
        }
        p.polyline(s, 1.5f, t.coral);
        p.polyline(b, 1.2f, t.modal);
        p.text("Strike / Bow schematic", 6, 12, 9, t.ink2);
    };

    dial("reso_softness", 561, 537, 111);
    dial("reso_buzz", 678, 537, 111);
    dial("reso_evenLevel", 561, 605, 111);
    dial("reso_shimmer", 678, 605, 111);
    addScreen(root, { 558, 490, 240, 46 }).content = [&root](Painter& p, float w, float h)
    {
        const auto& t = p.theme();
        // Indicative response: Tilt (+-6 dB shelves at 500 Hz / 2 kHz), Shimmer sparkle at 6.8 kHz,
        // Buzz upper band above ~350 Hz, Softness relaxing the top end. Log axis 50 Hz..16 kHz.
        auto* tiltBinding = root.binding("reso_tilt");
        const float tilt = tiltBinding ? tiltBinding->normalised() * 2.0f - 1.0f : 0.0f;
        const float shimmer = value(root, "reso_shimmer"), buzz = value(root, "reso_buzz"), soft = value(root, "reso_softness");
        const auto shelf = [](float f, float fc) { return 1.0f / (1.0f + std::pow(fc / f, 2.0f)); };
        std::vector<float> pts;
        const float mid = h * 0.5f + 2;
        for (int i = 0; i <= 80; ++i)
        {
            const float u = static_cast<float>(i) / 80.0f, f = 50.0f * std::pow(320.0f, u);
            const float db = 6.0f * tilt * (shelf(f, 2000.0f) - (1.0f - shelf(f, 500.0f)))
                           + 4.0f * shimmer * shelf(f, 6800.0f) + 2.5f * buzz * shelf(f, 350.0f) - 3.0f * soft * shelf(f, 2400.0f);
            pts.push_back(6 + u * (w - 12));
            pts.push_back(mid - db * 2.4f);
        }
        p.colour(t.screenLine);
        p.fill(6, mid, w - 12, 1);
        p.polyline(pts, 1.5f, t.reso);
        p.text("Tone schematic", 6, 11, 9, t.ink2);
        const char* labels[] { "100", "1k", "10k" };
        const float freqs[] { 100, 1000, 10000 };
        for (int i = 0; i < 3; ++i) p.text(labels[i], 6 + std::log(freqs[i] / 50.0f) / std::log(320.0f) * (w - 12), h - 4, 7.5f, t.screenDim, Align::Centre);
    };

    dial("reso_outputPosition", 828, 545, 234, ControlFace::Position);
    dial("reso_tilt", 948, 605, 110);
    dial("reso_combSpread", 831, 605, 110);
    addScreen(root, { 828, 491, 234, 55 }).content = [&root](Painter& p, float w, float h)
    {
        const auto& t = p.theme();
        const float spread = value(root, "reso_combSpread");
        const float cx = w * 0.5f, cy = h - 2, r = 41;
        p.colour(t.screenLine);
        p.arc(cx, cy, r + 6, -70, 70, 1.0f);
        p.fill(cx, cy - r - 8, 1, r + 8);
        for (int i = 0; i < 6; ++i)
        {
            // Engine pan law: pan = 0.5 + spread * (i/5 - 0.5).
            const float pan = 0.5f + spread * (static_cast<float>(i) / 5.0f - 0.5f);
            const float a = (-60.0f + 120.0f * pan) * kPi / 180.0f;
            const float x = cx + r * std::sin(a), y = cy - r * std::cos(a);
            const bool on = root.live().stringOn[static_cast<size_t>(i)];
            if (on) { p.colour(withAlpha(t.reso, 0.25f)); p.circle(x, y, 7); }
            p.colour(on ? t.reso : t.screenLine);
            p.circle(x, y, 4);
            p.text(std::to_string(i + 1), x, y - 7, 7.5f, t.screenDim, Align::Centre);
        }
        p.text("L", 8, 14, 8.0f, t.screenDim);
        p.text("R", w - 8, 14, 8.0f, t.screenDim, Align::Right);
    };
}
}
