// Headless interaction contract for the Visage kit (P2). Drives widgets with synthetic mouse events
// (no window, no GPU) and checks the gesture contract the host relies on:
// one begin/end pair per drag, reset and typed entry without stray gestures, disabled = inert.
#include "visage_shell/Shell.h"
#include "visage_shell/kit/Widgets.h"

#include <cmath>
#include <cstdio>
#include <map>
#include <memory>
#include <stdexcept>
#include <string>

using namespace ms::ui::kit;

namespace
{
int failures = 0;
void check(bool ok, const std::string& what)
{
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", what.c_str());
    failures += ok ? 0 : 1;
}

visage::MouseEvent mouse(float x, float y, int clicks = 1, bool shift = false, bool right = false)
{
    visage::MouseEvent e;
    e.position = { x, y };
    e.button_id = right ? visage::kMouseButtonRight : visage::kMouseButtonLeft;
    e.button_state = e.button_id;
    e.repeat_click_count = clicks;
    e.modifiers = shift ? visage::kModifierShift : 0;
    e.is_down = true;
    return e;
}

// P4: drive the Resochord page through the shell's design-space hit test.
void resochordPage(KitContext& ctx)
{
    std::map<std::string, std::unique_ptr<StaticBinding>> page;
    for (int s = 1; s <= 6; ++s)
        for (const char* field : { "On", "Freq", "Fb", "Damp", "Lv" })
            page["reso_c" + std::to_string(s) + field] = std::make_unique<StaticBinding>(field, s <= 3 ? 1.0f : 0.0f);
    for (int s = 1; s <= 6; ++s) page["reso_det" + std::to_string(s)] = std::make_unique<StaticBinding>("DETUNE", 0.5f);
    page["reso_outputPosition"] = std::make_unique<StaticBinding>("PICKUP", 0.18f);
    page["reso_scMode"] = std::make_unique<StaticBinding>("PITCH MODE", 0.0f);
    page["reso_scMode"]->withChoices({ "Free", "Scale", "Chord", "MIDI", "MIDI All" }, 0);
    page["reso_modelPosition"] = std::make_unique<StaticBinding>("STRING MODEL", 0.0f);
    int selected = -1;
    ms::ui::ShellCallbacks callbacks;
    callbacks.onSelectString = [&selected](int s) { selected = s; };
    ms::ui::ShellBindings bindings;
    bindings.find = [&page](const std::string& id) -> Binding* { auto f = page.find(id); return f == page.end() ? nullptr : f->second.get(); };
    ms::ui::ShellRoot root(ctx, bindings, callbacks);
    const auto press = [&root](float x, float y, int clicks = 1) -> KitFrame*
    {
        auto* frame = root.hit(x, y);
        if (frame) frame->mouseDown(mouse(x - frame->designRect().x, y - frame->designRect().y, clicks));
        return frame;
    };
    const auto drag = [](KitFrame* frame, float x, float y)
    {
        frame->mouseDrag(mouse(x - frame->designRect().x, y - frame->designRect().y));
        frame->mouseUp(mouse(x - frame->designRect().x, y - frame->designRect().y));
    };
    const float rowY = 64 + 46;   // string 1 row centre (design space)
    auto& on5 = *page["reso_c5On"];
    press(26, rowY + 4 * 30);
    check(on5.normalised() == 1.0f && on5.begins == 1 && on5.ends == 1, "page: string 5 LED switches the string on with one gesture pair");
    auto& lv2 = *page["reso_c2Lv"];
    auto* bar = press(665 + 10, rowY + 30);
    check(bar != nullptr && lv2.begins == 1, "page: level bar press begins a gesture");
    drag(bar, 665 + 27.0f, rowY + 30);
    check(lv2.ends == 1 && std::abs(lv2.normalised() - 0.5f) < 0.01f, "page: level bar drag maps x to level, one pair");
    press(400, rowY + 3 * 30);
    check(selected == 3, "page: clicking a row selects that string (navigation only)");
    press(690 + 2 * 62 + 5, 337);
    check(selected == 2, "page: inspector selector picks string 3");
    // Inspector feedback knob follows the selected string and keeps a gesture on one parameter.
    ms::ui::ShellInfo info;
    info.selectedString = 2;
    root.setInfo(info);
    auto& fb3 = *page["reso_c3Fb"];
    auto& fb5 = *page["reso_c5Fb"];
    auto* knob = press(800, 400);
    check(knob != nullptr && fb3.begins == 1, "page: inspector knob edits the selected string");
    info.selectedString = 4;
    root.setInfo(info);
    drag(knob, 800, 360);
    check(fb3.ends == 1 && fb3.sets >= 1 && fb5.begins == 0 && fb5.sets == 0, "page: selection change mid-drag cannot split the gesture");
    auto& pickup = *page["reso_outputPosition"];
    auto* handle = press(170 + 0.18f * 427, 91);
    check(handle != nullptr && pickup.begins == 1, "page: pickup handle grabs");
    drag(handle, 170 + 0.5f * 427, 91);
    check(pickup.ends == 1 && std::abs(pickup.normalised() - 0.5f) < 0.02f, "page: pickup handle drag moves the pickup");
    auto& model = *page["reso_modelPosition"];
    press(22 + 3.5f * 236 / 5, 565);
    check(std::abs(model.normalised() - 0.75f) < 0.001f && model.begins == 1 && model.ends == 1,
          "page: Prepared is the fourth anchor on the model rail");
    constexpr float modelX = 27 + 0.875f * 222;
    auto* rail = press(modelX, 597);
    check(rail != nullptr && std::abs(model.normalised() - 0.875f) < 0.01f,
          "page: clicking the upper rail jumps to the Prepared/Coupled midpoint");
    if (rail != nullptr) drag(rail, 249, 597);
    check(model.normalised() > 0.99f && model.begins == 2 && model.ends == 2,
          "page: one drag reaches Coupled on the same parameter");
    info.page = ms::ui::Page::Modal;
    root.setInfo(info);
    check(root.hit(26, rowY) == nullptr || root.hit(26, rowY)->designRect().w >= 800, "page: Resochord controls are inert while ModalSynth is shown");
}

void modalPage(KitContext& ctx)
{
    StaticBinding excite("EXCITE", 0.27f), listen("LISTEN", 0.41f), cutoff("CUTOFF", 0.6f),
        type("TYPE", 0), frequency("FREQUENCY", 0.6f), shape("SHAPE", 0), pipe("PIPE", 0), hitY("STRIKE Y", 0.5f);
    cutoff.disabled();
    type.withChoices({ "Off", "LP", "HP", "BP", "Comb", "Formant", "Hi Shelf" }, 0);
    pipe.setVisible(false);
    hitY.setVisible(false);
    const std::map<std::string, Binding*> controls {
        { "modal_excite", &excite }, { "modal_listen", &listen }, { "modal_excFiltCut", &cutoff }, { "modal_excFiltMode", &type },
        { "modal_freq", &frequency }, { "modal_shape", &shape }, { "modal_pipe", &pipe }, { "modal_hitY", &hitY }
    };
    ms::ui::ShellBindings bindings;
    bindings.find = [&controls](const std::string& id) -> Binding*
    {
        const auto found = controls.find(id);
        return found == controls.end() ? nullptr : found->second;
    };
    ms::ui::ShellRoot root(ctx, bindings, {});
    const auto press = [&root](float x, float y, int clicks = 1) -> KitFrame*
    {
        auto* frame = root.hit(x, y);
        if (frame) frame->mouseDown(mouse(x - frame->designRect().x, y - frame->designRect().y, clicks));
        return frame;
    };
    const auto drag = [](KitFrame* frame, float x, float y)
    {
        if (frame == nullptr) return;
        frame->mouseDrag(mouse(x - frame->designRect().x, y - frame->designRect().y));
        frame->mouseUp(mouse(x - frame->designRect().x, y - frame->designRect().y));
    };
    ms::ui::ShellInfo info;
    info.page = ms::ui::Page::Modal;
    root.setInfo(info);
    constexpr float exciteX = 750 + 79 + 0.27f * 165;
    constexpr float exciteY = 64 + 106;
    constexpr float listenX = 750 + 79 + 0.41f * 165;
    constexpr float listenY = 64 + 151;
    auto* exc = press(exciteX, exciteY);
    drag(exc, exciteX + 49.5f, exciteY);
    check(excite.begins == 1 && excite.ends == 1 && std::abs(excite.normalised() - 0.57f) < 0.01f
        && listen.sets == 0, "Modal body: excitation drag only edits excitation");
    auto* pickup = press(listenX, listenY);
    drag(pickup, listenX - 33, listenY);
    check(listen.begins == 1 && listen.ends == 1 && std::abs(listen.normalised() - 0.21f) < 0.01f,
          "Modal body: pickup drag is independent and has one begin/end pair");
    auto* blocked = press(880, 630);
    drag(blocked, 880, 580);
    check(dynamic_cast<Knob*>(blocked) != nullptr && cutoff.begins == 0 && cutoff.sets == 0, "Modal input: disabled cutoff ignores drags");
    check(dynamic_cast<Dropdown*>(root.hit(960, 661)) != nullptr && type.choices().size() == 7,
          "Modal input: all seven filter options have a dropdown on the page");
    press(304, 400, 2);
    check(frequency.textEdits == 1 && frequency.lastEditRect.y == 398, "Modal pitch: frequency readout requests typed entry");

    auto* pickupAgain = press(listenX - 33, listenY);
    info.page = ms::ui::Page::Resochord;
    root.setInfo(info);
    drag(pickupAgain, listenX + 100, listenY);
    check(pickupAgain != nullptr && listen.begins == 2 && listen.ends == 2 && listen.sets == 1 && root.hit(listenX, listenY) != pickupAgain,
          "Modal body: changing pages ends the gesture and removes the pickup hit target");

    info.page = ms::ui::Page::Modal;
    info.modalModel = 1;
    pipe.setVisible(true);
    shape.setVisible(false);
    excite.setVisible(false);
    listen.setVisible(false);
    root.setInfo(info);
    check(root.hit(466, 384) == nullptr && dynamic_cast<Toggle*>(root.hit(52, 643)) != nullptr,
          "Modal legacy Strings: pipe replaces unavailable Modal controls");
    info.modalModel = 2;
    pipe.setVisible(false);
    hitY.setVisible(true);
    root.setInfo(info);
    check(root.hit(52, 643) == nullptr && dynamic_cast<Knob*>(root.hit(607, 585)) != nullptr,
          "Modal legacy Grid: Strike Y is reachable and Pipe is absent");
}
void masterPage(KitContext& ctx)
{
    using ms::ui::Page;
    StaticBinding blend("Blend", 0.38f), mix("Dry / Wet", 0.5f), output("Output", 2.0f / 3, "0.0 dB"),
        limiter("Limiter", 1), bypass("Bypass", 0), source("Source", 0), target("Target", 0),
        articulation("Articulation", 0), pitch("Pitched Pulse", 0), hammer("Hammer", 0.4f), hardness("Hardness", 0.5f);
    output.withRange(-24, 12);
    source.withChoices({ "Audio", "MIDI", "Audio + MIDI" }, 0);
    target.withChoices({ "ModalSynth", "Resochord", "Both" }, 0);
    articulation.withChoices({ "Strike", "Sustain" }, 0);
    const std::map<std::string, Binding*> midi {
        { "modal_exciter", &source }, { "exciter_target", &target }, { "exciter_articulation", &articulation },
        { "modal_excPitch", &pitch }, { "modal_hammer", &hammer }, { "modal_hardness", &hardness }
    };
    Page requested = Page::Modal;
    ms::ui::ShellRoot root(ctx, { &blend, &mix, &output, &limiter, &bypass,
        [&midi](const std::string& id) { const auto found = midi.find(id); return found == midi.end() ? nullptr : found->second; } },
        { [&requested](ms::ui::Command command)
          {
              if (command == ms::ui::Command::ShowMaster) requested = Page::Master;
          }, {}, {} });
    const auto press = [&root](float x, float y) -> KitFrame*
    {
        auto* frame = root.hit(x, y);
        if (frame != nullptr) frame->mouseDown(mouse(x - frame->designRect().x, y - frame->designRect().y));
        return frame;
    };
    ms::ui::ShellInfo info;
    info.page = Page::Modal;
    root.setInfo(info);
    check(root.hit(390, 453) == nullptr && root.hit(550, 453) == nullptr, "ModalSynth has no exciter toggles");
    press(310, 24);
    check(requested == Page::Master, "Master Play is reachable from the header");
    info.page = requested;
    root.setInfo(info);
    check(root.hit(180, 543) == nullptr && root.hit(272, 695) == nullptr, "Master routes and blend-free footer have no hit target");
    press(648, 460);
    press(391, 530);
    press(748, 641);
    press(924, 641);
    check(source.choiceIndex() == 2 && source.selections == 1 && pitch.sets == 1 && limiter.sets == 1 && bypass.sets == 1,
          "Master toggles send exactly one write to each existing binding");
    auto* ring = press(540, 250);
    auto* hard = press(668, 596);
    check(ring != nullptr && hard != nullptr && blend.begins == 1 && hardness.begins == 1, "Master ring and MIDI arc begin gestures");
    info.page = Page::Resochord;
    root.setInfo(info);
    check(blend.ends == 1 && hardness.ends == 1 && root.hit(272, 695) != nullptr,
          "Leaving Master ends both gestures and exposes the shared engine blend shortcut");
    check(output.zeroPosition() && std::abs(*output.zeroPosition() - 2.0f / 3) < 0.0001f,
          "Signed range normalizes zero at the actual datum");
}

}

int main()
{
    KitContext ctx(FontSet {});
    ctx.k = 1.0f;

    {
        KitContext otherContext(FontSet {});
        ms::ui::ShellRoot root(ctx, {}, {}), other(otherContext, {}, {});
        ms::ui::ShellInfo info;
        info.skin = 1;
        root.setInfo(info);
        const auto popupUses = [](ms::ui::ShellRoot& shell, const Theme& theme)
        {
            visage::Brush background, text;
            return shell.palette()->color({}, visage::PopupMenu::PopupMenuBackground, background)
                && shell.palette()->color({}, visage::PopupMenu::PopupMenuText, text)
                && background.gradient().sample(0).toARGB() == theme.surface
                && text.gradient().sample(0).toARGB() == theme.ink;
        };
        check(popupUses(root, kLimestone) && popupUses(other, kCarbon),
              "popup backgrounds and text follow the current instance theme");
        info.skin = 0;
        root.setInfo(info);
        check(popupUses(root, kCarbon), "popup colors switch back to Carbon");
    }

    {   // Knob drag: one begin/end pair, 200 design px = full range, Shift = 10x finer.
        StaticBinding b("FEEDBACK", 0.25f, "25 %");
        Knob knob(ctx, { 100, 100, 112, 70 }, b, &Theme::reso);
        const float x = 79, cy = 31;
        knob.mouseDown(mouse(x, cy));
        knob.mouseDrag(mouse(x, cy - 50));
        knob.mouseDrag(mouse(x, cy - 100));
        knob.mouseUp(mouse(x, cy - 100));
        check(b.begins == 1 && b.ends == 1 && b.sets == 2, "knob drag sends exactly one gesture pair");
        check(std::abs(b.normalised() - 0.75f) < 1e-4f, "knob 100 px drag moves half the range");
        knob.mouseDown(mouse(x, cy, 1, true));
        knob.mouseDrag(mouse(x, cy + 100, 1, true));
        knob.mouseUp(mouse(x, cy + 100));
        check(std::abs(b.normalised() - 0.70f) < 1e-4f, "Shift drag is 10x finer");
        knob.mouseDown(mouse(x, cy));
        knob.mouseDrag(mouse(x, cy - 1000));
        knob.mouseUp(mouse(x, cy - 1000));
        check(b.normalised() == 1.0f, "knob value clamps to the range");
        const int begins = b.begins;
        knob.mouseDown(mouse(x, cy, 2));
        check(b.resets == 1 && b.begins == begins && !knob.isDragging(), "double-click on the arc restores default, no drag gesture");
        knob.mouseDown(mouse(56, cy, 2));
        check(b.textEdits == 1 && b.resets == 1, "double-click on the value requests typed entry");
        check(b.lastEditRect.x >= knob.designRect().x && b.lastEditRect.y > knob.designRect().y
              && b.lastEditRect.x + b.lastEditRect.w <= knob.designRect().x + knob.designRect().w, "typed-entry rect lies inside the knob, in root coordinates");
    }
    {   // Keyboard edits use the same gestures and current value box as pointer edits.
        StaticBinding b("Tilt", 0.5f);
        Knob knob(ctx, { 50, 50, 112, 70 }, b, &Theme::reso);
        check(knob.keyPress({ visage::KeyCode::Right, 0, true })
              && std::abs(b.normalised() - 0.51f) < 1e-4f && b.begins == 1 && b.ends == 1,
              "arrow key adjusts the arc with one gesture pair");
        check(knob.keyPress({ visage::KeyCode::Return, 0, true }) && b.textEdits == 1,
              "Return opens the arc's native value entry");
        knob.mouseDown(mouse(56, 31));
        b.disabled();
        knob.mouseDrag(mouse(56, 10));
        knob.mouseUp(mouse(56, 10));
        check(b.begins == 2 && b.sets == 1 && b.ends == 2 && !knob.isDragging()
              && !knob.keyPress({ visage::KeyCode::Return, 0, true }),
              "automation disabling the arc ends its drag and blocks writes and typed entry");
    }
    {   // Disabled controls are inert.
        StaticBinding b("OFF", 0.5f);
        b.disabled();
        Knob knob(ctx, { 50, 50, 112, 44 }, b, &Theme::reso);
        knob.mouseDown(mouse(40, 50));
        knob.mouseDrag(mouse(40, 0));
        knob.mouseUp(mouse(40, 0));
        knob.mouseDown(mouse(40, 50, 2));
        check(b.begins == 0 && b.sets == 0 && b.resets == 0 && b.normalised() == 0.5f, "disabled knob ignores drag and reset");
    }
    {   // Segmented: click selects the item under the pointer, re-click of the active one is a no-op.
        StaticBinding b("Pitch mode", 0);
        b.withChoices({ "Free", "Scale", "Chord", "MIDI", "All" }, 0);
        Segmented seg(ctx, DesignRect { 0, 0, 300, 24 }, b, &Theme::reso);
        seg.mouseDown(mouse(150, 12));
        check(b.choiceIndex() == 2 && b.selections == 1, "segmented click selects the third item");
        seg.mouseDown(mouse(140, 12));
        check(b.selections == 1, "clicking the active segment does not write again");
        check(seg.keyPress({ visage::KeyCode::Right, 0, true }) && b.choiceIndex() == 3 && b.selections == 2,
              "arrow key selects the next segment");
        b.disabled();
        check(!seg.keyPress({ visage::KeyCode::Left, 0, true }) && b.selections == 2,
              "disabled segments ignore arrow keys");
    }
    {   // Toggle: one gesture pair per click, flips the value.
        StaticBinding b("Link", 1);
        Toggle toggle(ctx, DesignRect { 0, 0, 90, 20 }, b, &Theme::reso);
        toggle.mouseDown(mouse(10, 10));
        check(b.normalised() == 0.0f && b.begins == 1 && b.ends == 1, "toggle click flips with one gesture pair");
        check(toggle.keyPress({ visage::KeyCode::Space, 0, true })
              && b.normalised() == 1.0f && b.begins == 2 && b.ends == 2, "Space flips the toggle with one gesture pair");
    }
    {   // FineSlider: absolute horizontal drag, one pair.
        StaticBinding b("Fine", 0);
        FineSlider slider(ctx, DesignRect { 0, 0, 112, 20 }, b, &Theme::reso);
        slider.mouseDown(mouse(6, 10));
        slider.mouseDrag(mouse(56, 10));
        slider.mouseUp(mouse(56, 10));
        check(b.begins == 1 && b.ends == 1 && std::abs(b.normalised() - 0.5f) < 1e-4f, "fine slider maps x to value with one pair");
    }
    {   // Readout: double-click asks the host for typed entry over the whole readout.
        StaticBinding b("Frequency", .5f, "392.00 Hz");
        Readout readout(ctx, DesignRect { 10, 20, 170, 40 }, b, &Theme::reso);
        readout.mouseDown(mouse(20, 20, 1));
        readout.mouseDown(mouse(20, 20, 2));
        check(b.textEdits == 1 && b.lastEditRect.x == 10 && b.lastEditRect.w == 170, "readout double-click requests typed entry");
    }
    resochordPage(ctx);
    modalPage(ctx);
    masterPage(ctx);
    std::printf("%s: %d failure(s)\n", failures == 0 ? "PASS" : "FAIL", failures);
    return failures == 0 ? 0 : 1;
}
