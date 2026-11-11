#include "NativeValueEditor.h"
#if JUCE_WINDOWS
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

struct NativeValueEditor::Impl
{
    explicit Impl(NativeValueEditor& component) : owner(component) {}
    NativeValueEditor& owner;
#if JUCE_WINDOWS
    HWND window = nullptr;
    WNDPROC original = nullptr;
    HFONT font = nullptr;
    bool pending = false;
    unsigned generation = 0;
    static LRESULT CALLBACK procedure(HWND window, UINT message, WPARAM first, LPARAM second)
    {
        auto* self = reinterpret_cast<Impl*>(GetWindowLongPtrW(window, GWLP_USERDATA));
        if (self == nullptr) return DefWindowProcW(window, message, first, second);
        if (message == WM_GETDLGCODE) return DLGC_WANTALLKEYS | DLGC_WANTCHARS;
        if (message == WM_KEYDOWN && (first == VK_RETURN || first == VK_ESCAPE))
        {
            self->finish(first == VK_RETURN);
            return 0;
        }
        if (message == WM_KILLFOCUS) self->finish(false);
        return CallWindowProcW(self->original, window, message, first, second);
    }
    void finish(bool commit)
    {
        if (pending) return;
        pending = true;
        const auto value = owner.text();
        // Commit asynchronously: host notification may close the plugin editor.
        // Never destroy a native EDIT or its owner inside its own window proc.
        juce::MessageManager::callAsync([safe = juce::Component::SafePointer<NativeValueEditor>(&owner), value, commit, token = generation]
        {
            if (safe == nullptr || safe->impl_->generation != token) return;
            safe->impl_->pending = false;
            if (commit && safe->onCommit)
            {
                if (!safe->onCommit(value) && safe != nullptr) safe->focusAndSelectAll();
            }
            else if (safe->onCancel) safe->onCancel();
        });
    }
#endif
};

NativeValueEditor::NativeValueEditor() : impl_(std::make_unique<Impl>(*this))
{
    fallback_.setSelectAllWhenFocused(true);
    fallback_.setFont(juce::Font(juce::FontOptions(13.0f)));
    fallback_.onReturnKey = [this] { if (onCommit) onCommit(fallback_.getText()); };
    fallback_.onEscapeKey = [this] { if (onCancel) onCancel(); };
    fallback_.onFocusLost = [this] { if (onCancel) onCancel(); };
    addChildComponent(fallback_);
}

NativeValueEditor::~NativeValueEditor() { close(); }

void NativeValueEditor::begin(const juce::String& value)
{
    close();
    setVisible(true);
#if JUCE_WINDOWS
    if (auto* peer = getPeer())
    {
        const auto parent = static_cast<HWND>(peer->getNativeHandle());
        impl_->window = CreateWindowExW(0, L"EDIT", value.toWideCharPointer(),
            WS_CHILD | WS_VISIBLE | WS_BORDER | ES_CENTER | ES_AUTOHSCROLL,
            0, 0, 1, 1, parent, nullptr, GetModuleHandleW(nullptr), nullptr);
        if (impl_->window != nullptr)
        {
            SetWindowLongPtrW(impl_->window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(impl_.get()));
            impl_->original = reinterpret_cast<WNDPROC>(SetWindowLongPtrW(impl_->window, GWLP_WNDPROC,
                reinterpret_cast<LONG_PTR>(&Impl::procedure)));
            const auto rectangle = juce::Desktop::getInstance().getDisplays().logicalToPhysical(getScreenBounds());
            const float scale = static_cast<float>(rectangle.getHeight()) / static_cast<float>(juce::jmax(1, getHeight()));
            impl_->font = CreateFontW(-juce::roundToInt(13.0f * scale), 0, 0, 0, FW_NORMAL, FALSE, FALSE,
                FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                DEFAULT_PITCH, L"Segoe UI");
            SendMessageW(impl_->window, WM_SETFONT, reinterpret_cast<WPARAM>(impl_->font), TRUE);
            resized();
            focusAndSelectAll();
            return;
        }
    }
#endif
    fallback_.setText(value, false);
    fallback_.setVisible(true);
    fallback_.setBounds(getLocalBounds());
    fallback_.grabKeyboardFocus();
}

void NativeValueEditor::close()
{
#if JUCE_WINDOWS
    ++impl_->generation;
    if (impl_->window != nullptr)
    {
        const auto window = impl_->window;
        impl_->window = nullptr;
        SetWindowLongPtrW(window, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(impl_->original));
        SetWindowLongPtrW(window, GWLP_USERDATA, 0);
        DestroyWindow(window);
    }
    if (impl_->font != nullptr) { DeleteObject(impl_->font); impl_->font = nullptr; }
    impl_->pending = false;
#endif
    fallback_.setVisible(false);
    setVisible(false);
}

void NativeValueEditor::focusAndSelectAll()
{
#if JUCE_WINDOWS
    if (impl_->window != nullptr)
    {
        SetFocus(impl_->window);
        SendMessageW(impl_->window, EM_SETSEL, 0, -1);
        return;
    }
#endif
    fallback_.grabKeyboardFocus();
    fallback_.selectAll();
}

juce::String NativeValueEditor::text() const
{
#if JUCE_WINDOWS
    if (impl_->window != nullptr)
    {
        const int length = GetWindowTextLengthW(impl_->window);
        std::wstring buffer(static_cast<size_t>(length + 1), L'\0');
        GetWindowTextW(impl_->window, buffer.data(), length + 1);
        return juce::String(buffer.c_str());
    }
#endif
    return fallback_.getText();
}

void* NativeValueEditor::nativeHandle() const noexcept
{
#if JUCE_WINDOWS
    return impl_->window;
#else
    return nullptr;
#endif
}

void NativeValueEditor::resized()
{
    fallback_.setBounds(getLocalBounds());
#if JUCE_WINDOWS
    if (impl_->window != nullptr)
    {
        const auto bounds = juce::Desktop::getInstance().getDisplays().logicalToPhysical(getScreenBounds());
        POINT point {bounds.getX(), bounds.getY()};
        ScreenToClient(GetParent(impl_->window), &point);
        SetWindowPos(impl_->window, HWND_TOP, point.x, point.y, bounds.getWidth(), bounds.getHeight(), SWP_NOACTIVATE);
    }
#endif
}
