#include "VisageView.h"
#include "Shell.h"

#include <visage/app.h>

#include <cmath>
#include <cstdio>
#include <map>

namespace ms::ui
{
using visage::Dimension;

struct VisageView::Impl
{
    Impl(ShellCallbacks cb, const kit::FontSet& fonts, ShellBindings b) : ctx(fonts), callbacks(std::move(cb)), bindings(b) {}
    kit::KitContext ctx;
    ShellCallbacks callbacks;
    ShellBindings bindings;
    ShellInfo info;
    ShellLive live;
    std::unique_ptr<visage::ApplicationWindow> window;
    std::unique_ptr<ShellRoot> shell;
};

VisageView::VisageView(ShellCallbacks callbacks, const kit::FontSet& fonts, ShellBindings bindings)
    : impl_(std::make_unique<Impl>(std::move(callbacks), fonts, bindings)) {}

VisageView::~VisageView() { detach(); }

bool VisageView::attach(void* parent, int physicalWidth, int physicalHeight)
{
    detach();
    if (parent == nullptr || physicalWidth <= 0 || physicalHeight <= 0) return false;
    auto& d = *impl_;
    d.window = std::make_unique<visage::ApplicationWindow>();
    // Window first, frame tree second (the order JUCE+Visage needed on macOS, issue #47).
    d.window->show(Dimension::nativePixels(static_cast<float>(physicalWidth)),
                   Dimension::nativePixels(static_cast<float>(physicalHeight)), parent);
    if (!d.window->isShowing() || d.window->window() == nullptr)
    {
        d.window.reset();
        return false;
    }
    d.shell = std::make_unique<ShellRoot>(d.ctx, d.bindings, d.callbacks);
    d.window->addChild(d.shell.get());
    d.window->onResize() += [&d] { if (d.shell && d.window) d.shell->setBounds(d.window->localBounds()); };
    d.shell->setBounds(d.window->localBounds());
    d.shell->setInfo(d.info);
    d.shell->setLive(d.live);
    return true;
}

void VisageView::detach()
{
    auto& d = *impl_;
    if (d.window)
    {
        if (d.shell) d.window->removeChild(d.shell.get());
        d.window->close();
    }
    d.shell.reset();
    d.window.reset();
}

bool VisageView::isAttached() const noexcept { return impl_->window != nullptr && impl_->window->isShowing(); }

void VisageView::setPhysicalSize(int physicalWidth, int physicalHeight)
{
    if (impl_->window && physicalWidth > 0 && physicalHeight > 0)
        impl_->window->setNativeWindowDimensionsFromHost(physicalWidth, physicalHeight);
}

void* VisageView::nativeHandle() const noexcept
{
    return impl_->window && impl_->window->window() ? impl_->window->window()->nativeHandle() : nullptr;
}

bool VisageView::saveAttachedScreenshot(const std::string& path)
{
    if (!isAttached()) return false;
    impl_->window->drawWindow();
    const auto& shot = impl_->window->takeScreenshot();
    if (shot.width() == 0 || shot.height() == 0) return false;
    shot.save(path);
    return true;
}

void VisageView::setInfo(const ShellInfo& info)
{
    impl_->info = info;
    if (impl_->shell) impl_->shell->setInfo(info);
}

void VisageView::setLive(const ShellLive& live)
{
    impl_->live = live;
    if (impl_->shell) impl_->shell->setLive(live);
}

bool VisageView::saveSnapshotPng(const ShellInfo& info, const ShellLive& live, const kit::FontSet& fonts, float scale,
                                 const std::string& path, int* width, int* height, SnapshotExciter example)
{
    // Static stand-ins for the five global controls (values from the v3 mockup).
    kit::StaticBinding blend("BLEND", 0.62f, "38% R / 62% M"), mix("DRY / WET", 0.5f, "50%"),
        output("Output", 24.0f / 36.0f, "0.0 dB"), limiter("LIMITER", 1.0f, "On"), bypass("BYPASS", 0.0f, "Off");
    // ...and for the Resochord page (board 01 values).
    std::map<std::string, std::unique_ptr<kit::StaticBinding>> page;
    const auto put = [&page](const std::string& id, const char* label, float v, std::string text = {}) -> kit::StaticBinding&
    {
        auto& slot = page[id];
        slot = std::make_unique<kit::StaticBinding>(label, v, std::move(text));
        return *slot;
    };
    put("reso_scMode", "PITCH MODE", 0, "Chord").withChoices({ "Free", "Scale", "Chord", "MIDI", "MIDI All" }, 2);
    put("reso_scRoot", "ROOT", 0).withChoices({ "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" }, 0);
    put("reso_scType", "CHORD", 0).withChoices({ "Major Triad", "Lydian 13th", "Fifths" }, 1);
    put("reso_detuneSens", "DETUNE", 0.32f, "0.32");
    put("reso_combLink", "LINK", 1, "On");
    put("reso_stringLoop", "LOOP", 1, "On");
    const float hz[] { 261.6f, 329.6f, 392.0f, 493.9f, 587.3f, 698.5f }, lv[] { .86f, .72f, .80f, .55f, .60f, .48f };
    const char* det[] { "+0.0 ct", "-19.8 ct", "-7.6 ct", "+27.4 ct", "+15.1 ct", "-29.1 ct" };
    for (int s = 0; s < 6; ++s)
    {
        const auto n = std::to_string(s + 1);
        char text[32];
        std::snprintf(text, sizeof(text), "%.1f Hz", static_cast<double>(hz[s]));
        put("reso_c" + n + "On", "ON", s < 4 ? 1.0f : 0.0f);
        put("reso_c" + n + "Freq", "FREQUENCY", 0.47f, text);
        put("reso_c" + n + "Fb", "FEEDBACK", 0.80f, "80%");
        put("reso_c" + n + "Damp", "DAMPING", 0.62f, "8.00 kHz");
        put("reso_c" + n + "Lv", "LEVEL", lv[s], std::to_string(static_cast<int>(lv[s] * 100.0f + 0.5f)) + "%");
        put("reso_det" + n, "Detune", 0.49f, det[s]).withRange(-100, 100);
    }
    put("reso_combMode", "STRING MODEL", 0.2f, "Harmonic / Negative 0.40");
    put("reso_classicDispersion", "Classic Dispersion", 0.0f);
    put("reso_modelExtension", "Model extension", 0.0f).withChoices({"Off", "Coupled Strings"}, 0);
    put("reso_strike", "STRIKE", 0.35f, "0.35");
    put("reso_exciteAir", "AIR", 0.2f, "0.20");
    put("reso_bow", "BOW", 0.0f, "0.00");
    put("reso_bowPressure", "PRESSURE", 0.5f, "0.50");
    put("reso_softness", "SOFTNESS", 0.45f, "0.45");
    put("reso_buzz", "BUZZ", 0.12f, "0.12");
    put("reso_evenLevel", "EVEN", 0.3f, "0.30");
    put("reso_shimmer", "SHIMMER", 0.6f, "0.60");
    put("reso_outputPosition", "PICKUP", 0.18f, "0.18");
    put("reso_tilt", "Tilt", 0.6f, "+0.20").withRange(-1, 1);
    put("reso_combSpread", "SPREAD", 0.7f, "0.70");
    // Board 02 uses the same bindings as the live ModalSynth page, including its disabled states.
    const bool modal = info.modalModel == 0, grid = info.modalModel == 2;
    put("modal_scMode", "PITCH MODE", 0).withChoices({ "Free", "Scale", "Scale All", "MIDI", "MIDI All" }, 1);
    put("modal_scRoot", "ROOT", 0).withChoices({ "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" }, 9);
    put("modal_scType", "SCALE", 0).withChoices({ "Major", "Natural Minor", "Harmonic Minor" }, 0);
    put("modal_freq", "FREQUENCY", 220.0f / 5000, "220.0 Hz").withRange(0, 5000).withSecondary("A3");
    put("modal_shape", "SHAPE", 0.37f / 7, "Plate / Beam 0.37").withRange(0, 7).setVisible(modal);
    put("modal_mat", "MATERIAL", 0, "Metal").withRange(0, 4).setVisible(modal);
    put("modal_freeze", "FREEZE", 0, "Off");
    put("modal_decay", "DECAY", 0.3148f, "1.00 s").withPlainValue(1.0f);
    put("modal_bright", "BRIGHT", 0.35f, "0.70").withRange(0, 2).setVisible(!grid);
    put("modal_stretch", "STRUCT", 0.25f, "0.25").setVisible(modal);
    put("modal_spread", "SPREAD", 0.50f, "1.00").withRange(0, 2).setVisible(!grid);
    put("modal_inharm", "INHARM", 0, "0.00");
    put("modal_tension", "TENSION", 0, "0.00").setVisible(modal);
    put("modal_pipe", "PIPE", 0, "Off").setVisible(info.modalModel == 1);
    put("modal_excite", "EXCITE", 0.27f, "0.27").setVisible(modal || grid);
    put("modal_listen", "LISTEN", 0.41f, "0.41").setVisible(modal || grid);
    put("modal_hitY", "STRIKE Y", 0.5f, "0.50").setVisible(grid);
    put("modal_stereo", "ODD/EVEN", 0, "0.00").setVisible(modal);
    put("modal_modes", "MODES", 20.0f / 28, "24").withRange(4, 32).setVisible(modal);
    put("modal_decEnv", "DEC ENV", 0.30f, "0.30").setVisible(modal);
    put("modal_harmonics", "DRIVE", 0, "0.00");
    put("modal_excFiltMode", "TYPE", 0).withChoices({ "Off", "LP", "HP", "BP", "Comb", "Formant", "Hi Shelf" }, 3);
    put("modal_excFiltCut", "CUTOFF", 0.7163f, "5.0 kHz").withPlainValue(5000);
    put("modal_excShelfGain", "SHELF", 0, "0 dB").withRange(0, 36).disabled();
    const bool audio = example == SnapshotExciter::Audio, sustain = example == SnapshotExciter::Sustain;
    put("modal_exciter", "Source", audio ? 0.0f : 1.0f).withChoices({ "Audio", "MIDI", "Audio + MIDI" }, audio ? 0 : 2);
    auto& target = put("exciter_target", "Target", audio ? 0.0f : 1.0f);
    target.withChoices({ "ModalSynth", "Resochord", "Both" }, audio ? 0 : 2);
    const int articulation = sustain ? 1 : 0;
    auto& articulationBinding = put("exciter_articulation", "Articulation", static_cast<float>(articulation));
    articulationBinding.withChoices({ "Strike", "Sustain" }, articulation);
    auto& pulse = put("modal_excPitch", "Pitched Pulse", 0, "Off");
    auto& hammer = put("modal_hammer", "Hammer", audio ? 0.0f : 0.4f, audio ? "0.00" : "0.40");
    auto& hardness = put("modal_hardness", "Hardness", 0.5f, "0.50");
    if (audio) { target.disabled(); articulationBinding.disabled(); }
    if (audio || sustain) { pulse.disabled(); hammer.disabled(); hardness.disabled(); }
    put("modal_velBright", "Vel → Bright", 0.20f, "0.20").setVisible(modal);
    output.withRange(-24, 12);
    const auto find = [&page](const std::string& id) -> kit::Binding*
    {
        const auto found = page.find(id);
        return found == page.end() ? nullptr : found->second.get();
    };
    kit::KitContext ctx(fonts);
    ctx.skin = info.skin;
    visage::ApplicationEditor editor;
    ShellRoot shell(ctx, ShellBindings { &blend, &mix, &output, &limiter, &bypass, find }, ShellCallbacks {});
    editor.addChild(&shell);
    editor.onResize() += [&] { shell.setBounds(editor.localBounds()); };
    shell.setInfo(info);
    shell.setLive(live);
    editor.setWindowless(static_cast<int>(std::lround(kDesignWidth * scale)), static_cast<int>(std::lround(kDesignHeight * scale)));
    const auto& shot = editor.takeScreenshot();
    if (width) *width = shot.width();
    if (height) *height = shot.height();
    const bool ok = shot.width() > 0 && shot.height() > 0;
    if (ok) shot.save(path);
    editor.removeChild(&shell);
    return ok;
}
}
