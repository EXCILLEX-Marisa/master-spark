// v3 Resochord page (P4). Board 01 of docs/ui-redesign/mockups/master-spark-ui-v3.html:
// strings screen (six strings, energy waves, on-screen On LED / level bar / pickup handle,
// two-octave keyboard), PITCH, STRING n inspector, MODEL / EXCITE / TONE / SPACE with mini screens.
// Every control is a kit::Binding found by parameter id; nothing here knows about JUCE.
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
constexpr float kX = 12, kY = 56;              // page origin (design space)
constexpr float kWaveX0 = kX + 128, kWaveX1 = kX + 640;
constexpr float kLevelX = kX + 686, kLevelW = 110;

std::string stringId(int string, const char* field) { return "reso_c" + std::to_string(string + 1) + field; }
std::string detuneId(int string) { return "reso_det" + std::to_string(string + 1); }

int midiForHz(float hz) { return hz > 1.0f ? static_cast<int>(std::lround(69.0 + 12.0 * std::log2(hz / 440.0))) : -1; }

std::string noteName(int midi)
{
    static constexpr const char* names[] { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    if (midi < 0 || midi > 127) return "-";
    return std::string(names[midi % 12]) + std::to_string(midi / 12 - 1);
}

std::string fixed(float v, int decimals)
{
    char buffer[32];
    std::snprintf(buffer, sizeof(buffer), "%.*f", decimals, static_cast<double>(v));
    return buffer;
}

float rowY(int string) { return kY + 50.0f + static_cast<float>(string) * 28.0f; }

// Forwards to the binding of the currently selected string. The target is latched at begin() so a
// selection change mid-drag can never split one gesture across two parameters.
class SelectedString final : public Binding
{
public:
    SelectedString(ShellRoot& root, std::string field, std::string label) : root_(root), field_(std::move(field)), label_(std::move(label)) {}
    float normalised() const override { auto* b = target(); return b ? b->normalised() : 0.0f; }
    std::string label() const override { return label_; }
    std::string valueText() const override { auto* b = target(); return b ? b->valueText() : std::string(); }
    std::string secondaryText() const override
    {
        const int s = root_.info().selectedString;
        const int midi = midiForHz(root_.live().stringHz[static_cast<size_t>(s)]);
        return field_ == "Freq" ? noteName(midi) : std::string();
    }
    std::string help() const override { auto* b = target(); return b ? b->help() : std::string(); }
    bool enabled() const override { auto* b = target(); return b && b->enabled(); }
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
        const float w = rect_.w, h = rect_.h;
        p.colour(t.screen);
        p.rounded(0, 0, w, h, 5);
        p.screenGrid(0, 0, w, h);
        p.colour(0x59000000);
        p.topRounded(1, 1, w - 2, 3, 2);
        p.colour(t.line);
        p.border(0, 0, w, h, 5, 1.0f);
        p.text("STRINGS", 14, 20, 10.0f, t.screenText, Align::Left, true);
        auto* mode = root_.binding("reso_scMode");
        auto* scale = root_.binding("reso_scType");
        std::string context = mode ? mode->valueText() : std::string();
        if (scale && scale->choiceIndex() >= 0) context += "  /  " + scale->choices()[static_cast<size_t>(scale->choiceIndex())];
        p.text(context, 78, 20, 9.5f, t.screenDim);
        p.text("drag level   click LED on/off   drag pickup", w - 14, 20, 9.0f, t.screenDim, Align::Right);
        // Pickup position line (handle frame sits on top).
        if (auto* pickup = root_.binding("reso_outputPosition"))
        {
            const float px = kWaveX0 - kX + (kWaveX1 - kWaveX0) * std::clamp(pickup->normalised(), 0.0f, 1.0f);
            p.colour(t.master);
            for (float y = 34; y < 214; y += 7) p.segment(px, y, px, y + 3, 1.0f, false);
        }
        // Two-octave keyboard (C4..B5): string notes filled, scale dots, root marker.
        const float kx = kWaveX0 - kX, kw = (kWaveX1 - kWaveX0) / 14.0f, ky = 222;
        p.text("C4 - B5", 14, ky + 15, 9.0f, t.screenDim);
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
                if (pc == info.rootPitchClass) { p.colour(t.master); p.circle(x + kw * 0.5f, ky + 15, 2.5f); }
                else if (info.showScale && info.scaleMask[static_cast<size_t>(pc)] && !stringKey[static_cast<size_t>(semi)])
                { p.colour(t.screenDim); p.circle(x + kw * 0.5f, ky + 15, 1.6f); }
            }
        const std::pair<int, int> blacks[] { { 1, 0 }, { 3, 1 }, { 6, 3 }, { 8, 4 }, { 10, 5 } };
        for (int o = 0; o < 2; ++o)
            for (const auto& [pc, i] : blacks)
            {
                const int semi = o * 12 + pc;
                const float x = kx + static_cast<float>(o * 7 + i + 1) * kw - kw * 0.3f;
                p.colour(stringKey[static_cast<size_t>(semi)] ? t.reso : 0xff05070a);
                p.rounded(x, ky, kw * 0.6f, 12, 1.5f);
                if (pc == info.rootPitchClass) { p.colour(t.master); p.circle(x + kw * 0.3f, ky + 8, 2.0f); }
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
        : KitFrame(ctx, { kX + 6, rowY(string) - 12, 818, 26 }), root_(root), string_(string) {}
    void draw(visage::Canvas& canvas) override
    {
        Painter p(canvas, ctx_);
        const auto& t = p.theme();
        const auto& live = root_.live();
        const bool selected = root_.info().selectedString == string_;
        const bool on = live.stringOn[static_cast<size_t>(string_)];
        const float cy = 13;
        if (selected) { p.colour(withAlpha(t.reso, 0.12f)); p.rounded(0, 0, rect_.w, rect_.h, 3); p.colour(t.reso); p.rounded(0, 0, 2.5f, rect_.h, 1); }
        if (on) { p.colour(withAlpha(t.reso, 0.25f)); p.circle(14, cy + 1, 7); }
        p.colour(on ? t.reso : t.screenLine);
        p.circle(14, cy + 1, 4);
        const float hz = live.stringHz[static_cast<size_t>(string_)];
        p.text(std::to_string(string_ + 1), 26, cy + 5, 9.0f, t.screenDim, Align::Left, true);
        p.text(noteName(midiForHz(hz)), 38, cy + 5, 12.0f, on ? t.screenText : t.screenDim, Align::Left, true);
        p.text(fixed(hz, 1), 112, cy + 5, 9.0f, t.screenDim, Align::Right);
        // Energy wave: amplitude from the measured loop peak, half-wave count from the pitch.
        const float x0 = kWaveX0 - rect_.x, x1 = kWaveX1 - rect_.x;
        const float amp = on ? 1.5f + 9.0f * root_.stringEnergy(string_) : 0.0f;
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
        p.polyline(pts, 1.5f, on ? t.reso : t.screenLine, on);
        if (auto* det = root_.binding(detuneId(string_))) p.text(det->valueText(), x1 + 12, cy + 5, 8.5f, t.screenDim);
        if (auto* level = root_.binding(stringId(string_, "Lv")))
        {
            const float bx = kLevelX - rect_.x, v = std::clamp(level->normalised(), 0.0f, 1.0f);
            p.colour(t.screenLine);
            p.rounded(bx, cy - 3, kLevelW, 8, 2);
            p.colour(on ? t.reso : withAlpha(t.screenDim, 0.5f));
            p.rounded(bx, cy - 3, kLevelW * v, 8, 2);
            p.colour(t.screenText);
            p.rounded(bx + kLevelW * v - 1.5f, cy - 6, 3, 14, 1);
            p.text(level->valueText(), rect_.w - 4, cy + 5, 9.0f, t.screenDim, Align::Right);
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
            level->set(std::clamp((x - kLevelX) / kLevelW, 0.0f, 1.0f));
            redraw();
            return;
        }
        if (root_.callbacks().onSelectString) root_.callbacks().onSelectString(string_);
    }
    void mouseDrag(const visage::MouseEvent& e) override
    {
        if (!dragging_) return;
        dragging_->set(std::clamp((designX(e) + rect_.x - kLevelX) / kLevelW, 0.0f, 1.0f));
        redraw();
    }
    void mouseUp(const visage::MouseEvent&) override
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
    Binding* dragging_ = nullptr;
};

// Pickup handle along the top of the strings screen.
class PickupHandle final : public KitFrame
{
public:
    PickupHandle(KitContext& ctx, ShellRoot& root) : KitFrame(ctx, { kWaveX0 - 8, kY + 24, kWaveX1 - kWaveX0 + 16, 16 }), root_(root) {}
    void draw(visage::Canvas& canvas) override
    {
        auto* b = root_.binding("reso_outputPosition");
        if (!b) return;
        Painter p(canvas, ctx_);
        const float x = 8 + (rect_.w - 16) * std::clamp(b->normalised(), 0.0f, 1.0f);
        p.colour(p.theme().master);
        p.canvas().triangleDown((x - 6) * p.k(), 3.0f * p.k(), 12.0f * p.k());
        p.text("pickup " + b->valueText(), x + 10, 12, 8.5f, p.theme().master);
    }
    void mouseDown(const visage::MouseEvent& e) override
    {
        auto* b = root_.binding("reso_outputPosition");
        if (!b || !b->enabled() || !e.isLeftButton()) return;
        if (e.repeatClickCount() >= 2) { b->reset(); return; }
        dragging_ = b;
        b->begin();
        b->set(valueAt(e));
    }
    void mouseDrag(const visage::MouseEvent& e) override { if (dragging_) { dragging_->set(valueAt(e)); redraw(); } }
    void mouseUp(const visage::MouseEvent&) override { if (dragging_) dragging_->end(); dragging_ = nullptr; }
    void mouseEnter(const visage::MouseEvent&) override
    {
        if (auto* b = root_.binding("reso_outputPosition")) ctx_.hover("PICKUP", b->help());
    }
private:
    float valueAt(const visage::MouseEvent& e) const { return std::clamp((designX(e) - 8) / (rect_.w - 16), 0.0f, 1.0f); }
    ShellRoot& root_;
    Binding* dragging_ = nullptr;
};

// ---- helpers for the lower modules ------------------------------------------------------------
float value(ShellRoot& root, const char* id) { auto* b = root.binding(id); return b ? b->normalised() : 0.0f; }

void addKnob(ShellRoot& root, const char* id, float cx, float cy, float d, Token dot, bool bipolar = false, bool big = false,
             float frameWidth = 0.0f, bool showValue = true)
{
    if (auto* b = root.binding(id))
    {
        KnobSpec spec;
        spec.diameter = d;
        spec.accent = &Theme::reso;
        spec.dot = dot;
        spec.bipolar = bipolar;
        spec.bigLabel = big;
        spec.frameWidth = frameWidth;
        spec.showValue = showValue;
        root.add<Knob>(Page::Resochord, cx, cy, spec, *b);
    }
}

Screen& addScreen(ShellRoot& root, DesignRect r) { return root.add<Screen>(Page::Resochord, r); }
}

void addResochordPage(ShellRoot& root)
{
    const auto R = Page::Resochord;
    // Strings screen and its on-screen controls.
    root.add<StringsScreen>(R, DesignRect { kX, kY, 830, 250 }, root);
    for (int s = 0; s < 6; ++s) root.add<StringRow>(R, root, s);
    root.add<PickupHandle>(R, root);

    // PITCH (row A, left).
    const float ay = kY + 262;
    root.add<Module>(R, DesignRect { kX, ay, 400, 120 }, "PITCH", "1", &Theme::reso, Glyph::Key);
    if (auto* b = root.binding("reso_scMode")) root.add<Segmented>(R, DesignRect { kX + 14, ay + 32, 372, 24 }, *b, &Theme::reso);
    if (auto* b = root.binding("reso_scRoot")) root.add<Dropdown>(R, DesignRect { kX + 14, ay + 78, 62, 28 }, *b, &Theme::reso);
    if (auto* b = root.binding("reso_scType")) root.add<Dropdown>(R, DesignRect { kX + 84, ay + 78, 166, 28 }, *b, &Theme::reso);
    addKnob(root, "reso_detuneSens", kX + 278, ay + 86, 28, &Theme::yellow, false, false, 0.0f, false);
    if (auto* b = root.binding("reso_combLink")) root.add<Toggle>(R, DesignRect { kX + 312, ay + 70, 76, 20 }, *b, &Theme::reso);
    if (auto* b = root.binding("reso_stringLoop")) root.add<Toggle>(R, DesignRect { kX + 312, ay + 94, 76, 20 }, *b, &Theme::reso);

    // STRING n inspector (row A, right) — bindings follow the selected string.
    auto& inspector = root.add<Module>(R, DesignRect { kX + 408, ay, 422, 120 }, "STRING", "2", &Theme::reso, Glyph::Wave);
    inspector.titleProvider = [&root]
    {
        const int s = root.info().selectedString;
        return "STRING " + std::to_string(s + 1) + "  " + noteName(midiForHz(root.live().stringHz[static_cast<size_t>(s)]));
    };
    inspector.rightProvider = [&root] { return root.info().linked && root.info().selectedString > 0 ? std::string("linked to string 1") : std::string(); };
    auto make = [&root](std::unique_ptr<Binding> binding) -> Binding& { return root.own(std::move(binding)); };
    auto& selector = make(std::make_unique<StringSelection>(root));
    root.add<Segmented>(R, DesignRect { kX + 600, ay + 3, 140, 16 }, selector, &Theme::reso);
    auto& freq = make(std::make_unique<SelectedString>(root, "Freq", "FREQUENCY"));
    root.add<Readout>(R, DesignRect { kX + 422, ay + 32, 170, 40 }, freq, &Theme::reso);
    root.add<FineSlider>(R, DesignRect { kX + 416, ay + 80, 182, 20 }, freq, &Theme::reso);
    KnobSpec spec; spec.diameter = 40; spec.accent = &Theme::reso; spec.dot = &Theme::reso;
    root.add<Knob>(R, kX + 636, ay + 68, spec, make(std::make_unique<SelectedString>(root, "Fb", "FEEDBACK")));
    root.add<Knob>(R, kX + 710, ay + 68, spec, make(std::make_unique<SelectedString>(root, "Damp", "DAMPING")));
    KnobSpec det = spec; det.bipolar = true; det.dot = &Theme::yellow;
    root.add<Knob>(R, kX + 784, ay + 68, det, make(std::make_unique<SelectedString>(root, "det", "DETUNE")));

    // Row B: MODEL / EXCITE / TONE / SPACE, each with a mini screen.
    const float by = kY + 394;
    root.add<Module>(R, DesignRect { kX, by, 200, 238 }, "MODEL", "3", &Theme::reso, Glyph::Morph);
    root.add<Module>(R, DesignRect { kX + 208, by, 220, 238 }, "EXCITE", "4", &Theme::reso, Glyph::Spark);
    root.add<Module>(R, DesignRect { kX + 436, by, 220, 238 }, "TONE", "5", &Theme::reso, Glyph::Bars);
    root.add<Module>(R, DesignRect { kX + 664, by, 166, 238 }, "SPACE", "6", &Theme::reso, Glyph::Field);

    addKnob(root, "reso_combMode", kX + 100, by + 78, 70, &Theme::reso, false, true, 186.0f);
    addScreen(root, { kX + 12, by + 150, 176, 76 }).content = [&root](Painter& p, float, float h)
    {
        const auto& t = p.theme();
        const float position = value(root, "reso_combMode");   // 0..1 over Harmonic .. Negative .. Dispersion
        const std::vector<std::vector<float>> previews { { 1, 2, 3, 4, 5, 6, 7, 8 }, { 1, 3, 5, 7 }, { 1, 2.3f, 3.9f, 5.8f, 8.1f } };
        const char* names[] { "harm", "neg", "disp" };
        for (int i = 0; i < 3; ++i)
        {
            const float weight = std::clamp(1.0f - std::abs(position * 2.0f - static_cast<float>(i)), 0.0f, 1.0f);
            const float bx = 6.0f + static_cast<float>(i) * 58.0f;
            p.colour(withAlpha(t.reso, 0.35f + 0.65f * weight));
            for (float r : previews[static_cast<size_t>(i)])
            {
                const float lx = bx + 4 + std::log2(r) / 3.1f * 44.0f;
                p.segment(lx, h - 14, lx, h - 14 - 34.0f / std::sqrt(r), 1.6f, false);
            }
            p.text(names[i], bx + 26, h - 3, 8.0f, weight > 0.5f ? t.screenText : t.screenDim, Align::Centre);
        }
        p.colour(t.master);
        p.fill(6 + position * 164.0f, 6, 2, 48);
    };

    addKnob(root, "reso_strike", kX + 236, by + 66, 40, &Theme::coral);
    addKnob(root, "reso_exciteAir", kX + 291, by + 66, 40, &Theme::coral);
    addKnob(root, "reso_bow", kX + 346, by + 66, 40, &Theme::yellow);
    addKnob(root, "reso_bowPressure", kX + 401, by + 66, 40, &Theme::yellow);
    addScreen(root, { kX + 220, by + 150, 196, 76 }).content = [&root](Painter& p, float w, float h)
    {
        const auto& t = p.theme();
        // Strike: ~8 ms burst scaled by Strike; Bow: sustained level following input, scaled by Bow x Pressure.
        const float strike = value(root, "reso_strike"), bow = value(root, "reso_bow"), pressure = value(root, "reso_bowPressure");
        std::vector<float> s, b;
        for (int i = 0; i <= 60; ++i)
        {
            const float u = static_cast<float>(i) / 60.0f;
            const float burst = u < 0.06f ? u / 0.06f : std::exp(-(u - 0.06f) * 5.0f);
            s.push_back(6 + u * (w - 12)); s.push_back(h - 12 - burst * 52.0f * strike);
            b.push_back(6 + u * (w - 12)); b.push_back(h - 12 - 40.0f * bow * (0.4f + 0.6f * pressure) * (1.0f - std::exp(-u * 4.0f)));
        }
        p.polyline(s, 1.5f, t.coral, true);
        p.polyline(b, 1.2f, t.yellow);
        p.text("strike burst / bow sustain", 6, 12, 8.0f, t.screenDim);
    };

    addKnob(root, "reso_softness", kX + 464, by + 66, 40, &Theme::reso);
    addKnob(root, "reso_buzz", kX + 519, by + 66, 40, &Theme::coral);
    addKnob(root, "reso_evenLevel", kX + 574, by + 66, 40, &Theme::reso);
    addKnob(root, "reso_shimmer", kX + 629, by + 66, 40, &Theme::yellow);
    addScreen(root, { kX + 448, by + 150, 196, 76 }).content = [&root](Painter& p, float w, float h)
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
        p.polyline(pts, 1.5f, t.reso, true);
        const char* labels[] { "100", "1k", "10k" };
        const float freqs[] { 100, 1000, 10000 };
        for (int i = 0; i < 3; ++i) p.text(labels[i], 6 + std::log(freqs[i] / 50.0f) / std::log(320.0f) * (w - 12), h - 4, 7.5f, t.screenDim, Align::Centre);
    };

    addKnob(root, "reso_outputPosition", kX + 692, by + 66, 38, &Theme::master);
    addKnob(root, "reso_tilt", kX + 745, by + 66, 38, &Theme::master, true);
    addKnob(root, "reso_combSpread", kX + 798, by + 66, 38, &Theme::master);
    addScreen(root, { kX + 676, by + 150, 142, 76 }).content = [&root](Painter& p, float w, float h)
    {
        const auto& t = p.theme();
        const float spread = value(root, "reso_combSpread");
        const float cx = w * 0.5f, cy = h - 6, r = 52;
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
