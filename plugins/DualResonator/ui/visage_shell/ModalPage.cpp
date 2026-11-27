#include "Shell.h"

#include "dsp/ModalPresetData.h"
#include "dsp/ScaleQuantizer.h"
#include "dsp/lut_stiffness.inc"

#include <algorithm>
#include <cmath>
#include <complex>
#include <cstdio>
#include <numbers>

namespace ms::ui
{
using namespace kit;

namespace
{
constexpr auto modalPage = Page::Modal;
constexpr auto accent = &Theme::modal;
constexpr float pi = std::numbers::pi_v<float>;
constexpr DesignRect spectrumBounds { 20, 64, 710, 246 };
constexpr DesignRect bodyBounds { 750, 64, 310, 246 };

float value(const ShellRoot& root, const char* id, float fallback)
{
    if (const auto* binding = root.binding(id)) return binding->plainValue();
    return fallback;
}

std::string fixed(float v, int decimals)
{
    char text[32];
    std::snprintf(text, sizeof(text), "%.*f", decimals, static_cast<double>(v));
    return text;
}

struct PresetPosition
{
    int from, to;
    float blend;
};

template <class Presets>
PresetPosition position(const Presets& presets, float v)
{
    const int last = static_cast<int>(presets.size()) - 1;
    const int from = std::clamp(static_cast<int>(v), 0, last);
    return { from, std::min(from + 1, last), std::clamp(v - static_cast<float>(from), 0.0f, 1.0f) };
}

// Stable micro-detune for the preview, using the same seed and sequence as ModalSynth::prepare.
constexpr auto fixedDetune()
{
    std::array<float, ms::modal::presetModes> offsets {};
    std::uint64_t seed = 42;
    for (auto& offset : offsets)
    {
        seed = (seed * 0x5deece66dULL + 11) & 0xffffffffffffULL;
        offset = 2.0f * std::min(static_cast<float>(seed >> 16) / 4294967296.0f, 0.99999988f) - 1.0f;
    }
    return offsets;
}

float sampleRate(const ShellRoot& root)
{
    return root.live().sampleRate > 0.0f ? root.live().sampleRate : 48000.0f;
}

void drawModes(Painter& p, const ShellRoot& root)
{
    const auto& t = p.theme();
    p.text("Modal spectrum", 0, 14, 14, t.ink, Align::Left, true);
    if (const int model = root.info().modalModel; model != 0)
    {
        p.colour(withAlpha(t.modal, 0.22f));
        p.fill(0, 40, 144, 23);
        p.text("Legacy", 9, 56, 11, t.ink, Align::Left, true);
        p.text(model == 1 ? "Strings" : "Grid", 62, 56, 11, t.ink2);
        return;
    }

    const auto shape = position(ms::modal::shapePresets, value(root, "modal_shape", 0));
    const auto material = position(ms::modal::materialPresets, value(root, "modal_mat", 0));
    const int modes = std::clamp(static_cast<int>(value(root, "modal_modes", 24)), 0, ms::modal::presetModes);
    const int pitchMode = static_cast<int>(value(root, "modal_scMode", 0));
    const float sr = sampleRate(root);
    float f0 = value(root, "modal_freq", 220);
    ScaleQuantizer quantizer;
    quantizer.setRoot(static_cast<int>(value(root, "modal_scRoot", 0)));
    quantizer.setScaleType(static_cast<ScaleQuantizer::ScaleType>(static_cast<int>(value(root, "modal_scType", 0))));
    if (pitchMode != 0) f0 = quantizer.quantize(f0);

    const auto* shapeBinding = root.binding("modal_shape");
    const auto* materialBinding = root.binding("modal_mat");
    const std::string description = std::to_string(modes) + "   " + (shapeBinding ? shapeBinding->valueText() : "")
        + "   " + (materialBinding ? materialBinding->valueText() : "") + "   " + fixed(f0, 1) + " Hz";
    p.text(description, 710, 14, 10, t.ink2, Align::Right);
    p.text("Hz / parameter preview", 710, 237, 10, t.ink2, Align::Right);

    const float spread = value(root, "modal_spread", 1), inh = value(root, "modal_inharm", 0);
    const float structure = value(root, "modal_stretch", 0.25f) * 256.0f;
    const int stiffnessIndex = std::clamp(static_cast<int>(structure), 0, 256);
    float stiffness = std::lerp(kLutStiffness[stiffnessIndex], kLutStiffness[stiffnessIndex + 1],
                                structure - static_cast<float>(stiffnessIndex)) + 0.1f * inh * inh;
    float stretch = 1.0f;
    const float decay = value(root, "modal_freeze", 0) > 0.5f ? 10.0f : value(root, "modal_decay", 1);
    const float baseQ = 100.0f * std::pow(25.0f, (decay - 0.01f) / 9.99f);
    const float spreadNorm = spread * 0.5f;
    const float brightness = value(root, "modal_bright", 0.7f) * (1.0f - 0.2f * std::pow(1.0f - spreadNorm, 8.0f));
    const float recovery = spreadNorm * (2.0f - spreadNorm) * 0.1f;
    float loss = brightness <= 1.0f ? brightness * (2.0f - brightness) * 0.85f + 0.15f : 1.0f + (brightness - 1.0f) * 0.5f;
    float currentQ = baseQ;
    const float tau0 = baseQ * (1.0f + 4.0f * f0 / sr) / (pi * f0);
    const float excite = value(root, "modal_excite", 0.27f);
    const float listen = value(root, "modal_listen", 0.41f) * 0.998f + 0.001f;
    constexpr auto detune = fixedDetune();

    constexpr float gx = 23, gw = 673, baseline = 199;
    const float low = f0 >= 190.0f ? 150.0f : 20.0f;
    const float high = std::min(20000.0f, 0.49f * sr);
    if (high <= low) return;
    const auto toX = [low, high](float frequency) { return gx + gw * std::log(frequency / low) / std::log(high / low); };
    for (const float frequency : { 20.0f, 50.0f, 100.0f, 200.0f, 500.0f, 1000.0f, 2000.0f, 5000.0f, 10000.0f, 20000.0f })
    {
        if (frequency < low || frequency > high) continue;
        const float px = toX(frequency);
        p.colour(t.screenLine);
        p.segment(px, 49, px, baseline, 1, false);
        const auto label = frequency < 1000.0f ? fixed(frequency, 0) : fixed(frequency / 1000.0f, 0) + "k";
        p.text(label, px, baseline + 16, 10, t.screenDim, Align::Centre);
    }
    p.colour(withAlpha(t.screenDim, 0.6f));
    p.segment(gx, baseline, gx + gw, baseline, 1, false);

    for (int i = 0; i < modes; ++i)
    {
        const float ratio = std::lerp(ms::modal::shapePresets[shape.from].freqRatios[i],
                                      ms::modal::shapePresets[shape.to].freqRatios[i], shape.blend);
        float frequency = f0 * (1.0f + (ratio - 1.0f) * spread) * stretch * std::exp2(detune[i] * inh * inh * inh);
        if (pitchMode == 2 || pitchMode == 4) frequency = quantizer.quantize(frequency);
        frequency = std::max(20.0f, frequency);
        const float floor = pi * frequency * tau0 * std::pow(f0 / frequency, 0.75f)
            * (0.3f + 0.7f * std::min(brightness, 1.0f));
        const float q = std::min(5000.0f, std::max(currentQ * (1.0f + 4.0f * frequency / sr), floor));
        stretch += stiffness;
        stiffness *= stiffness < 0.0f ? 0.93f : 0.98f;
        loss += recovery * (1.0f - loss);
        currentQ *= loss;
        if (frequency < low || frequency > high || q < 10.0f) continue;

        const float mode = static_cast<float>(i + 1);
        const float exc = std::sin(pi * excite * mode), li = std::sin(pi * listen * mode);
        const float amp = std::lerp(ms::modal::materialPresets[material.from].amplitudes[i],
                                     ms::modal::materialPresets[material.to].amplitudes[i], material.blend);
        const float weight = amp * (exc * exc) * (li * li) * std::min(std::sqrt(q / 100.0f), 8.0f);
        const float px = toX(frequency), barHeight = 2.0f + 153.0f * std::pow(std::min(1.0f, weight), 0.35f);
        const float top = baseline - barHeight;
        const auto colour = i % 2 == 0 ? t.reso : t.modal;
        p.colour(colour);
        p.fill(px - 1, top, 2, barHeight);
        p.fill(px - 2, top, 4, 4);
        const float t60 = q * std::log(1000.0f) / (pi * frequency);
        p.segment(px + 4, top + 1, std::min(gx + gw, px + 5 + 15 * std::log1p(t60) / std::log(24.0f)), top + 1, 1, false);
        if (exc * exc > 0.5f)
        {
            p.colour(t.coral);
            p.circle(px, baseline + 5, 1.6f);
        }
    }

    const bool split = value(root, "modal_stereo", 0) > 0.0f;
    p.colour(t.reso); p.fill(8, 28, 6, 6);
    p.text(split ? "Odd / L" : "Odd", 19, 34, 10, t.ink2);
    p.colour(t.modal); p.fill(84, 28, 6, 6);
    p.text(split ? "Even / R" : "Even", 95, 34, 10, t.ink2);
    p.colour(t.ink2); p.segment(162, 31, 174, 31, 1, false);
    p.text("T60", 180, 34, 10, t.ink2);
    p.colour(t.coral); p.circle(225, 31, 2);
    p.text("Strong excitation", 233, 34, 10, t.ink2);
}

struct Point { float x, y; };
void drawBody(Painter& p, float shape, float x, float y, float size)
{
    const auto& t = p.theme();
    p.colour(t.surface2); p.fill(x, y, size, size);
    p.colour(t.track); p.border(x, y, size, size, 0, 1);
    const float orientation = shape * 0.33f;
    const float c = std::cos(orientation), s = std::sin(orientation);
    p.colour(t.modal);
    for (int j = 0; j < 37; ++j)
        for (int i = 0; i < 37; ++i)
        {
            const float u = static_cast<float>(i) / 36 - 0.5f, v = static_cast<float>(j) / 36 - 0.5f;
            const float a = u * c - v * s, b = u * s + v * c;
            const float pattern = std::cos(pi * (3 + shape * 0.3f) * a) * std::cos(pi * 5 * b)
                                - std::cos(pi * 5 * a) * std::cos(pi * (3 + shape * 0.3f) * b);
            if (std::abs(pattern - 0.25f) < 0.065f)
                p.fill(x + 2 + (size - 6) * (u + 0.5f), y + 2 + (size - 6) * (v + 0.5f), 2.4f, 2.4f);
        }
}

class BodyView final : public KitFrame
{
public:
    BodyView(KitContext& ctx, DesignRect bounds, ShellRoot& root)
        : KitFrame(ctx, bounds), root_(root), excite_(root.binding("modal_excite")), listen_(root.binding("modal_listen")) {}

    void draw(visage::Canvas& canvas) override
    {
        Painter p(canvas, ctx_);
        const auto& t = p.theme();
        p.colour(t.line); p.fill(0, 6, 1, 232);
        p.text("Body / Shape", 18, 14, 14, t.ink, Align::Left, true);
        p.text("Schematic", rect_.w, 14, 10, t.ink2, Align::Right);
        drawBody(p, value(root_, "modal_shape", 0), 67, 25, 189);
        if (excite_ != nullptr && excite_->visible())
        {
            const auto pt = handlePoint(*excite_, false);
            p.colour(t.ink); p.circle(pt.x, pt.y, 7.5f);
            p.colour(t.coral); p.circle(pt.x, pt.y, 6);
            p.text("Excite " + excite_->valueText(), 18, 234, 11, t.ink);
        }
        if (listen_ != nullptr && listen_->visible())
        {
            const auto pt = handlePoint(*listen_, true);
            p.polyline({ pt.x - 6, pt.y + 4, pt.x, pt.y - 6, pt.x + 6, pt.y + 4, pt.x - 6, pt.y + 4 }, 2, t.ink);
            const float k = p.k();
            p.colour(t.reso);
            p.canvas().triangle((pt.x - 5) * k, (pt.y + 3) * k, pt.x * k, (pt.y - 5) * k, (pt.x + 5) * k, (pt.y + 3) * k);
            p.text("Listen " + listen_->valueText(), rect_.w, 234, 11, t.ink, Align::Right);
        }
    }

    void mouseDown(const visage::MouseEvent& e) override
    {
        if (!e.isLeftButton() || active_ != nullptr) return;
        const float px = designX(e), py = designY(e);
        const auto distance = [this, px, py](const Binding* binding, bool pickup)
        {
            if (binding == nullptr || !binding->visible() || !binding->enabled()) return 1000.0f;
            const auto pt = handlePoint(*binding, pickup);
            return std::hypot(pt.x - px, pt.y - py);
        };
        const float ex = distance(excite_, false), li = distance(listen_, true);
        if (std::min(ex, li) > 12.0f) return;
        active_ = li < ex ? listen_ : excite_;
        if (e.repeatClickCount() >= 2)
        {
            active_->requestTextEdit(toRoot({ px - 30, py - 12, 60, 24 }));
            active_ = nullptr;
            return;
        }
        startX_ = px;
        startValue_ = active_->normalised();
        active_->begin();
        ctx_.hover(active_->label(), active_->help());
    }

    void mouseDrag(const visage::MouseEvent& e) override
    {
        if (active_ == nullptr || !active_->enabled()) return;
        active_->set(std::clamp(startValue_ + (designX(e) - startX_) / (e.isShiftDown() ? 1650.0f : 165.0f), 0.0f, 1.0f));
        redraw();
    }

    void mouseUp(const visage::MouseEvent&) override { cancelInteraction(); }

    void cancelInteraction() override
    {
        if (active_ != nullptr) active_->end();
        active_ = nullptr;
    }

private:
    Point handlePoint(const Binding& binding, bool pickup) const
    {
        const bool gridStrike = root_.info().modalModel == 2 && !pickup;
        const float y = gridStrike ? 37 + 165 * value(root_, "modal_hitY", 0.5f) : pickup ? 151.0f : 106.0f;
        return { 79 + 165 * binding.normalised(), y };
    }

    ShellRoot& root_;
    Binding* excite_;
    Binding* listen_;
    Binding* active_ = nullptr;
    float startX_ = 0, startValue_ = 0;
};

void drawFilter(Painter& p, const ShellRoot& root, float w, float h)
{
    using Complex = std::complex<float>;
    const int type = static_cast<int>(value(root, "modal_excFiltMode", 0));
    const float sr = sampleRate(root), cutoff = value(root, "modal_excFiltCut", 5000);
    const float gain = std::pow(10.0f, value(root, "modal_excShelfGain", 0) / 20.0f);
    const float delay = std::clamp(sr / cutoff, 1.0f, 2047.0f), delayInt = std::floor(delay);
    const float fraction = delay - delayInt;
    const auto lowCutRatio = std::tan(pi * std::min(cutoff / sr, 0.499f));
    const auto formantRatio = std::tan(pi * std::min(1.5f * cutoff / sr, 0.499f));
    const auto svf = [](Complex s, float k) { return 1.0f / (s * s + k * s + 1.0f); };
    std::vector<float> points;
    constexpr int steps = 100;
    points.reserve((steps + 1) * 2);
    for (int i = 0; i <= steps; ++i)
    {
        const float u = static_cast<float>(i) / steps;
        const float frequency = 40.0f * std::pow(std::min(20000.0f, 0.49f * sr) / 40.0f, u);
        const float warped = std::tan(pi * frequency / sr);
        const Complex s { 0, warped / lowCutRatio };
        Complex response = 1.0f;
        switch (type)
        {
            case 1: response = svf(s, 2); break;
            case 2: response = s * s * svf(s, 2); break;
            case 3: response = s * svf(s, 0.5f); break;
            case 4:
            {
                const float phase = -2.0f * pi * frequency / sr;
                const auto z = std::polar(1.0f, phase * delayInt) * ((1.0f - fraction) + fraction * std::polar(1.0f, -phase));
                response = 1.0f / (1.0f - 0.8f * z);
                break;
            }
            case 5:
            {
                const Complex second { 0, warped / formantRatio };
                response = 2.0f * (s * svf(s, 0.3f) + second * svf(second, 0.3f));
                break;
            }
            case 6: response = 1.0f + (gain - 1.0f) * s * s * svf(s, 1.5f); break;
            default: break;
        }
        const float db = 20.0f * std::log10(std::max(1e-4f, std::abs(response)));
        const float scale = type == 6 ? 42.0f : 20.0f;
        points.push_back(6 + u * (w - 12));
        points.push_back(6 + (h - 12) * (1.0f - std::clamp((db + 36.0f) / (36.0f + scale), 0.0f, 1.0f)));
    }
    const auto& t = p.theme();
    p.polyline(points, 1.5f, type == 0 ? t.screenDim : t.modal);
}

void drawPartialRatios(Painter& p, const ShellRoot& root, float w, float h)
{
    if (root.info().modalModel != 0) return;
    const auto shape = position(ms::modal::shapePresets, value(root, "modal_shape", 0));
    const float spread = value(root, "modal_spread", 1);
    const int count = std::min(12, static_cast<int>(value(root, "modal_modes", 24)));
    const auto ratio = [&](int i)
    {
        const auto a = ms::modal::shapePresets[shape.from].freqRatios[i];
        const auto b = ms::modal::shapePresets[shape.to].freqRatios[i];
        return 1 + (std::lerp(a, b, shape.blend) - 1) * spread;
    };
    const float end = std::log2(std::max(2.0f, ratio(count - 1)));
    for (int i = 0; i < count; ++i)
    {
        const float x = 4 + (w - 12) * std::log2(ratio(i)) / end;
        p.colour(p.theme().modal);
        p.segment(x, h - 17, x, h - 17 - (h - 22) / std::sqrt(static_cast<float>(i + 1)), 1.6f, false);
    }
    p.text("Shape / spread ratios", 0, h - 2, 10, p.theme().ink2);
}

void drawPositionWeights(Painter& p, const ShellRoot& root, float w, float h)
{
    if (root.info().modalModel != 0) return;
    const int count = std::max(1, static_cast<int>(value(root, "modal_modes", 24)));
    const float exc = value(root, "modal_excite", 0), listen = value(root, "modal_listen", 0);
    const float step = w / static_cast<float>(count), bar = step * 0.34f;
    for (int i = 0; i < count; ++i)
    {
        const float n = static_cast<float>(i + 1);
        const float a = std::sin(pi * exc * n), b = std::sin(pi * listen * n);
        const float x = static_cast<float>(i) * step, scale = h - 20;
        p.colour(p.theme().coral); p.fill(x, scale * (1 - a * a), bar, scale * a * a);
        p.colour(p.theme().reso); p.fill(x + bar + 1, scale * (1 - b * b), bar, scale * b * b);
    }
    p.text("Excite / Listen · position weights", 0, h - 3, 10, p.theme().ink2);
}
}

void addModalPage(ShellRoot& root)
{
    constexpr auto M = modalPage;
    const auto dial = [&root](const char* id, float x, float y, float w, ControlFace face = ControlFace::Arc, int stations = 0)
    {
        root.addBound<Knob>(modalPage, id, { x, y, w, 42 }, accent, face, stations);
    };
    root.add<Screen>(M, spectrumBounds).content = [&root](Painter& p, float, float) { drawModes(p, root); };
    root.add<BodyView>(M, bodyBounds, root);
    root.add<Screen>(M, DesignRect { 20, 315, 1040, 347 }).content = [](Painter& p, float w, float h)
    {
        p.colour(p.theme().line); p.fill(409, 0, 1, 119); p.fill(0, 125, w, 1);
        p.fill(340, 137, 1, h - 141); p.fill(700, 137, 1, h - 141);
    };

    root.add<Module>(M, DesignRect { 20, 313, 390, 118 }, "Pitch", accent, Glyph::Key);
    root.addBound<Segmented>(M, "modal_scMode", { 20, 341, 389, 25 }, accent);
    root.addBound<Dropdown>(M, "modal_scRoot", { 20, 393, 107, 27 }, accent);
    root.addBound<Dropdown>(M, "modal_scType", { 150, 393, 114, 27 }, accent);
    dial("modal_freq", 283, 378, 126, ControlFace::Position);

    root.add<Module>(M, DesignRect { 444, 313, 612, 118 }, "Body", accent, Glyph::Body);
    dial("modal_shape", 444, 365, 115, ControlFace::Morph, static_cast<int>(ms::modal::shapePresets.size()));
    dial("modal_mat", 570, 365, 110, ControlFace::Morph, static_cast<int>(ms::modal::materialPresets.size()));
    dial("modal_decay", 692, 365, 108);
    dial("modal_bright", 814, 365, 108);
    dial("modal_stretch", 939, 365, 115);
    root.addBound<Toggle>(M, "modal_freeze", { 444, 408, 100, 25 }, accent);
    root.addBound<Knob>(M, "modal_velBright", { 570, 405, 152, 33 }, accent);

    root.add<Module>(M, DesignRect { 20, 449, 320, 218 }, "Resonance", accent, Glyph::Bars);
    root.add<Screen>(M, DesignRect { 30, 480, 302, 70 }).content =
        [&root](Painter& p, float w, float h) { drawPartialRatios(p, root, w, h); };
    dial("modal_spread", 30, 563, 136);
    dial("modal_inharm", 188, 563, 136);
    dial("modal_tension", 30, 614, 136);
    root.addBound<Toggle>(M, "modal_pipe", { 30, 617, 100, 26 }, accent);

    root.add<Module>(M, DesignRect { 382, 449, 314, 218 }, "Position", accent, Glyph::Dot);
    root.add<Screen>(M, DesignRect { 389, 480, 302, 70 }).content =
        [&root](Painter& p, float w, float h) { drawPositionWeights(p, root, w, h); };
    dial("modal_excite", 389, 563, 91, ControlFace::Position);
    dial("modal_listen", 493, 563, 91, ControlFace::Position);
    dial("modal_stereo", 596, 563, 100);
    dial("modal_hitY", 596, 563, 100, ControlFace::Position);
    dial("modal_modes", 389, 614, 91, ControlFace::Steps, 29);
    dial("modal_decEnv", 493, 614, 93);

    root.add<Module>(M, DesignRect { 742, 449, 316, 218 }, "Input", accent, Glyph::Wave);
    root.add<Screen>(M, DesignRect { 742, 477, 306, 75 }).content =
        [&root](Painter& p, float w, float h) { drawFilter(p, root, w, h); };
    dial("modal_harmonics", 742, 563, 140);
    root.addBound<Dropdown>(M, "modal_excFiltMode", { 907, 578, 140, 25 }, accent);
    dial("modal_excFiltCut", 742, 614, 140);
    dial("modal_excShelfGain", 907, 614, 140);
}
}
