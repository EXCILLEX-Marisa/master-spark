#pragma once
#include <juce_gui_basics/juce_gui_basics.h>

class NativeValueEditor final : public juce::Component
{
public:
    NativeValueEditor();
    ~NativeValueEditor() override;
    void begin(const juce::String&);
    void close();
    void focusAndSelectAll();
    void resized() override;
    juce::String text() const;
    void* nativeHandle() const noexcept;
    std::function<bool(const juce::String&)> onCommit;
    std::function<void()> onCancel;
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
    juce::TextEditor fallback_;
};
