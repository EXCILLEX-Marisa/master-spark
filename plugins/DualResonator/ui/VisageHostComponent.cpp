#include "VisageHostComponent.h"
#include "BinaryData.h"
#include "DualResonatorProcessor.h"
#include "dsp/ScaleQuantizer.h"

#if JUCE_WINDOWS
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <juce_gui_basics/native/juce_ScopedThreadDPIAwarenessSetter_windows.h>
#endif

namespace
{
using ms::ui::Command;

#if JUCE_WINDOWS
constexpr wchar_t kHostClass[] = L"MasterSparkVisageHost";

LRESULT CALLBACK hostWindowProcedure(HWND window, UINT message, WPARAM first, LPARAM second)
{
    auto* owner = reinterpret_cast<VisageHostComponent*>(GetWindowLongPtrW(window, GWLP_USERDATA));
    if (message == WM_ERASEBKGND) return 1;   // Visage paints every pixel; avoid a white flash
    if (message == WM_SIZE && owner != nullptr)
    {
        owner->hostWindowResized(LOWORD(second), HIWORD(second));
        return 0;
    }
    return DefWindowProcW(window, message, first, second);
}

void registerHostClass()
{
    static const bool registered = []
    {
        WNDCLASSEXW windowClass {};
        windowClass.cbSize = sizeof(windowClass);
        windowClass.lpfnWndProc = hostWindowProcedure;
        windowClass.hInstance = GetModuleHandleW(nullptr);
        windowClass.lpszClassName = kHostClass;
        windowClass.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512));   // IDC_ARROW (wide form)
        return RegisterClassExW(&windowClass) != 0 || GetLastError() == ERROR_CLASS_ALREADY_EXISTS;
    }();
    juce::ignoreUnused(registered);
}
#endif

ms::ui::kit::FontSet fonts()
{
    return { { reinterpret_cast<const unsigned char*>(BinaryData::InterMedium_ttf), BinaryData::InterMedium_ttfSize },
             { reinterpret_cast<const unsigned char*>(BinaryData::InterSemiBold_ttf), BinaryData::InterSemiBold_ttfSize } };
}
}

VisageHostComponent::VisageHostComponent(DualResonatorProcessor& processor, ms::model::EditorModel& model, Bridge bridge)
    : processor_(processor), model_(model), bridge_(std::move(bridge))
{
    setComponentID("visageHost");
    setInterceptsMouseClicks(false, true);
    const auto onText = [this](ms::model::ControlModel& control, ms::ui::kit::DesignRect rect) { beginTextEdit(control, rect); };
    static const std::map<juce::String, std::string> shortLabels {
        { "reso_detuneSens", "Detune Sens." }, { "reso_exciteAir", "Air" }, { "reso_bowPressure", "Pressure" },
        { "reso_evenLevel", "Even" }, { "reso_outputPosition", "Pickup" }, { "reso_combSpread", "Spread" },
        { "reso_combLink", "Link" }, { "reso_stringLoop", "Loop" }, { "modal_bright", "Bright" },
        { "modal_stretch", "Struct" }, { "modal_inharm", "Inharm" }, { "modal_excite", "Excite" },
        { "modal_listen", "Listen" }, { "modal_stereo", "Odd / Even" }, { "modal_decEnv", "Dec Env" },
        { "modal_excFiltMode", "Type" }, { "modal_excShelfGain", "Shelf" }, { "modal_exciter", "Source" },
        { "modal_excPitch", "Pitched Pulse" }, { "modal_velBright", "Vel → Bright" },
        { "modal_hitY", "Strike Y" }, { "modal_pipe", "Pipe" } };
    const auto labelFor = [](const juce::String& id) { return shortLabels.count(id) ? shortLabels.at(id) : std::string(); };
    // Globals first (indices 0..4 feed ShellBindings), then every page control; all addressable by id.
    for (int index = 0; index < 5; ++index)
        bindings_.push_back(std::make_unique<ControlModelBinding>(model_.globalControl(index), onText, labelFor(model_.globalControl(index).parameterId())));
    for (auto* control : model_.controls())
        if (control->pageId() != ms::model::EditorModel::kEditorPage)
            bindings_.push_back(std::make_unique<ControlModelBinding>(*control, onText, labelFor(control->parameterId()),
                control->pageId() == ms::model::EditorModel::kResochordPage ? nullptr : &model_));
    for (auto& binding : bindings_) bindingById_[binding->model().parameterId().toStdString()] = binding.get();
    addChildComponent(edit_);
    edit_.onCommit = [this](const juce::String& text)
    {
        // ControlModel::commitText: the same unit parsing, rejection rules and single begin/end
        // gesture pair the UI contract test enforces for the JUCE editor.
        const bool ok = editing_ != nullptr && editingPage_ == model_.visagePage()
            && bindingById_.at(editing_->parameterId().toStdString())->enabled() && editing_->commitText(text);
        if (ok) { edit_.close(); editing_ = nullptr; statusTitle_.clear(); statusText_.clear(); }
        else { statusTitle_ = "INVALID"; statusText_ = "That value is not accepted here. Esc cancels."; }
        refresh();
        return ok;
    };
    edit_.onCancel = [this]
    {
        if (editing_ != nullptr) editing_->clearInputError();
        editing_ = nullptr;
        edit_.close();
        statusTitle_.clear();
        statusText_.clear();
        refresh();
    };
    rescanPresets();
}

VisageHostComponent::~VisageHostComponent() { detach(); }

void VisageHostComponent::setRenderingRequested(bool requested)
{
    requested_ = requested;
    attachFailed_ = false;
    updateAttachment();
}

bool VisageHostComponent::isRendering() const noexcept { return view_ != nullptr && view_->isAttached(); }
void* VisageHostComponent::visageNativeHandle() const noexcept { return view_ ? view_->nativeHandle() : nullptr; }

bool VisageHostComponent::saveVisageScreenshot(const juce::File& destination)
{
    refresh();
    return view_ && view_->saveAttachedScreenshot(destination.getFullPathName().toStdString()) && destination.existsAsFile();
}

void VisageHostComponent::parentHierarchyChanged() { updateAttachment(); }
void VisageHostComponent::visibilityChanged() { updateAttachment(); }

void VisageHostComponent::resized()
{
    updateAttachment();
    fitHostToPeer();
}

void VisageHostComponent::updateAttachment()
{
    auto* peer = getPeer();
    const bool want = requested_ && !attachFailed_ && isShowing() && peer != nullptr && !getLocalBounds().isEmpty();
    if (want && (!isRendering() || hostPeer_ != peer->getNativeHandle())) attach();
    else if (!want && view_ != nullptr) detach();
}

void VisageHostComponent::attach()
{
#if JUCE_WINDOWS
    if (attaching_) return;
    const juce::ScopedValueSetter<bool> guard(attaching_, true);
    detach();
    registerHostClass();
    auto* peer = getPeer();
    if (peer == nullptr) return;
    const auto parent = static_cast<HWND>(peer->getNativeHandle());
    const juce::ScopedThreadDPIAwarenessSetter dpiScope(parent);
    auto host = CreateWindowExW(0, kHostClass, L"", WS_CHILD | WS_VISIBLE | WS_CLIPCHILDREN | WS_CLIPSIBLINGS,
                                0, 0, 1, 1, parent, nullptr, GetModuleHandleW(nullptr), nullptr);
    if (host == nullptr) { attachFailed_ = true; return; }
    hostWindow_ = host;
    hostPeer_ = parent;
    fitHostToPeer();
    RECT client {};
    GetClientRect(host, &client);
    const int width = juce::jmax(1, static_cast<int>(client.right - client.left));
    const int height = juce::jmax(1, static_cast<int>(client.bottom - client.top));

    ms::ui::ShellCallbacks callbacks;
    // Commands may open modal JUCE UI or destroy this view (renderer switch): run them after the
    // Visage mouse handler has returned.
    callbacks.onCommand = [this](Command command)
    {
        juce::MessageManager::callAsync([safe = juce::Component::SafePointer<VisageHostComponent>(this), command]
        {
            if (safe != nullptr) safe->handleCommand(command);
        });
    };
    callbacks.onPresetSelected = [this](int index)
    {
        juce::MessageManager::callAsync([safe = juce::Component::SafePointer<VisageHostComponent>(this), index]
        {
            if (safe != nullptr) safe->selectPreset(index);
        });
    };
    callbacks.onSelectString = [this](int string)
    {
        juce::MessageManager::callAsync([safe = juce::Component::SafePointer<VisageHostComponent>(this), string]
        {
            if (safe != nullptr && safe->bridge_.onSelectString) safe->bridge_.onSelectString(string);
            if (safe != nullptr) safe->refresh();
        });
    };
    ms::ui::ShellBindings shellBindings { bindings_[0].get(), bindings_[1].get(), bindings_[2].get(), bindings_[3].get(), bindings_[4].get(),
        [this](const std::string& id) -> ms::ui::kit::Binding*
        {
            const auto found = bindingById_.find(id);
            return found == bindingById_.end() ? nullptr : found->second;
        } };
    view_ = std::make_unique<ms::ui::VisageView>(std::move(callbacks), fonts(), shellBindings);
    SetWindowLongPtrW(host, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(this));
    if (!view_->attach(host, width, height))
    {
        attachFailed_ = true;   // keep the JUCE editor; Settings shows the failure
        detach();
        return;
    }
    refresh();
#else
    attachFailed_ = true;
#endif
}

void VisageHostComponent::detach()
{
    edit_.close();
    editing_ = nullptr;
    if (view_ != nullptr) view_->detach();
    view_.reset();
#if JUCE_WINDOWS
    if (hostWindow_ != nullptr)
    {
        auto host = static_cast<HWND>(hostWindow_);
        hostWindow_ = nullptr;
        hostPeer_ = nullptr;
        nativeBounds_ = {};
        SetWindowLongPtrW(host, GWLP_USERDATA, 0);
        DestroyWindow(host);
    }
#endif
}

void VisageHostComponent::fitHostToPeer()
{
#if JUCE_WINDOWS
    auto* peer = getPeer();
    if (hostWindow_ == nullptr || peer == nullptr || peer->getNativeHandle() != hostPeer_) return;
    // JUCE component coordinates already include the editor's transform. Convert to native
    // pixels once, in the peer's DPI context, before sending the size to the GPU child.
    const auto area = peer->getComponent().getLocalArea(this, getLocalBounds()).toFloat();
    const auto bounds = (area * static_cast<float>(peer->getPlatformScaleFactor())).toNearestInt();
    if (bounds == nativeBounds_ || bounds.isEmpty()) return;
    const auto host = static_cast<HWND>(hostWindow_);
    const juce::ScopedThreadDPIAwarenessSetter dpiScope(host);
    if (SetWindowPos(host, nullptr, bounds.getX(), bounds.getY(), bounds.getWidth(), bounds.getHeight(),
                     SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOOWNERZORDER))
        nativeBounds_ = bounds;
#endif
}

void VisageHostComponent::hostWindowResized(int physicalWidth, int physicalHeight)
{
    if (view_ != nullptr) view_->setPhysicalSize(physicalWidth, physicalHeight);
}

// ---- presets ---------------------------------------------------------------------------------
void VisageHostComponent::rescanPresets()
{
    const auto current = presetIndex_ >= 0 && presetIndex_ < static_cast<int>(library_.entries().size())
        ? library_.entries()[static_cast<size_t>(presetIndex_)].file : juce::File();
    library_.scan(PresetLibrary::defaultRoots());
    presetItems_.clear();
    for (const auto& entry : library_.entries())
        presetItems_.push_back({ entry.name.toStdString(), entry.tag.toStdString(), entry.purpose.toStdString(), entry.factory });
    presetIndex_ = current == juce::File() ? -1 : library_.indexOf(current);
}

bool VisageHostComponent::selectPreset(int index)
{
    if (!library_.load(index, processor_)) return false;
    presetIndex_ = index;
    presetName_ = library_.entries()[static_cast<size_t>(index)].name;
    refresh();
    return true;
}

bool VisageHostComponent::stepPreset(int delta)
{
    return selectPreset(library_.step(presetIndex_, delta));
}

void VisageHostComponent::presetFileLoaded(const juce::File& file)
{
    rescanPresets();
    presetIndex_ = library_.indexOf(file);
    presetName_ = file.getFileNameWithoutExtension();
    refresh();
}

void VisageHostComponent::handleCommand(Command command)
{
    if (command == Command::PresetPrevious) { stepPreset(-1); return; }
    if (command == Command::PresetNext) { stepPreset(1); return; }
    if (bridge_.onCommand) bridge_.onCommand(command);
    if (command == Command::ShowMaster || command == Command::ShowResochord || command == Command::ShowModal) refresh();
}

// ---- typed entry ---------------------------------------------------------------------------
void VisageHostComponent::beginTextEdit(ms::model::ControlModel& control, ms::ui::kit::DesignRect rect)
{
    editing_ = &control;
    editingPage_ = model_.visagePage();
    // Design coordinates equal editor coordinates (both 1080×720 logical); widen the box so the
    // EDIT is comfortable to type into. NativeValueEditor places the Win32 EDIT above the Visage
    // window (HWND_TOP among the peer's children).
    const auto area = juce::Rectangle<float>(rect.x, rect.y, rect.w, rect.h).toNearestInt().expanded(8, 4);
    edit_.setBounds(area.constrainedWithin(getLocalBounds()));
    edit_.toFront(false);
    edit_.begin(juce::String(control.value(), 9));
    statusTitle_ = "TYPING";
    statusText_ = "Units as shown (" + control.displayText().toStdString() + "). Enter commits, Esc cancels.";
    refresh();
}

// ---- per-tick state --------------------------------------------------------------------------
void VisageHostComponent::refresh()
{
    if (!attaching_) updateAttachment();
    if (view_ == nullptr) return;
    fitHostToPeer();
    if (editing_ != nullptr && (editingPage_ != model_.visagePage()
        || !bindingById_.at(editing_->parameterId().toStdString())->enabled()))
    {
        editing_->clearInputError();
        edit_.close();
        editing_ = nullptr;
        statusTitle_.clear();
        statusText_.clear();
    }
    ms::ui::ShellInfo info;
    info.skin = bridge_.skin ? bridge_.skin() : 0;
    info.page = model_.visagePage();
    info.modalModel = model_.modalModel();
    info.version = JucePlugin_VersionString;
    info.presets = presetItems_;
    info.presetIndex = presetIndex_;
    info.presetName = presetName_.toStdString();
    info.uiScalePercent = bridge_.uiScalePercent ? bridge_.uiScalePercent() : 100;
    info.statusTitle = statusTitle_;
    info.statusText = statusText_;
    // Resochord page context.
    info.selectedString = model_.selectedString();
    const int root = juce::roundToInt(model_.control("reso_scRoot").value());
    info.rootPitchClass = juce::jlimit(0, 11, root);
    const int pitchMode = juce::roundToInt(model_.control("reso_scMode").value());
    info.showScale = pitchMode == 1;
    info.showRoot = pitchMode == 1 || pitchMode == 2;
    ScaleQuantizer quantizer;
    quantizer.setRoot(info.rootPitchClass);
    quantizer.setScaleType(static_cast<ScaleQuantizer::ScaleType>(juce::jlimit(0, ScaleQuantizer::NUM_SCALE_TYPES - 1,
        juce::roundToInt(model_.control("reso_scType").value()))));
    for (int pc = 0; pc < 12; ++pc) info.scaleMask[static_cast<size_t>(pc)] = quantizer.quantizeNote(60 + pc) == 60 + pc;
    info.linked = model_.control("reso_combLink").value() > 0.5;
    view_->setInfo(info);

    ms::ui::ShellLive live;
    const auto t = processor_.readTelemetry();
    live.peak = { t.peak[0], t.peak[1] };
    live.gainReductionDb = t.gainReductionDb;
    live.sampleRate = static_cast<float>(processor_.getSampleRate());
    live.resochordAwake = t.resochordAwake;
    live.modalAwake = t.modalAwake;
    live.bypassed = t.bypassed;
    live.lastNote = t.lastNote;
    live.lastVelocity = t.lastVelocity;
    live.load = t.load;
    for (size_t i = 0; i < 6; ++i) live.stringPeak[i] = t.stringPeak[i];
    scope_.resize(192);
    processor_.readScope(scope_.data(), static_cast<int>(scope_.size()));
    live.scope = scope_;
    for (int i = 0; i < 6; ++i)
    {
        const float published = processor_.getStringHz(i);
        live.stringHz[static_cast<size_t>(i)] = published > 0 ? published : static_cast<float>(model_.stringControl(i, ms::model::EditorModel::Freq).value());
        live.stringOn[static_cast<size_t>(i)] = model_.stringControl(i, ms::model::EditorModel::On).value() > 0.5;
    }
    view_->setLive(live);
}
