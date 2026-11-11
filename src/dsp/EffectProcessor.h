#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_audio_processors/juce_audio_processors.h>

/**
 * EffectProcessor — 所有 DSP 效果模块的统一基类
 *
 * 设计目标：
 *   - 为 Resochord、ModalSynth（产品名 Physical Resonator）、Vocoder、
 *     SpectralTonalizer 提供统一接口
 *   - 让 PluginProcessor 可以通过基类指针调用任何效果模式
 *   - 每个子类独立管理自己的内部状态和延迟线缓冲区
 *
 * 生命周期：
 *   1. 构造 → 2. prepare() → 3. process() 循环 → 4. reset() 或析构
 *   prepare() 在采样率/块大小改变时被调用（对应 JUCE 的 prepareToPlay）
 */
class EffectProcessor
{
public:
    virtual ~EffectProcessor() = default;

    // ========================================================================
    // 初始化与状态管理
    // ========================================================================

    /**
     * 在开始处理之前调用，设置采样率和最大块大小。
     * 子类在此分配延迟线缓冲区等资源。
     *
     * @param sampleRate    宿主当前采样率（如 44100.0, 48000.0, 96000.0）
     * @param maxBlockSize  宿主可能发送的最大音频块大小（单位：采样点数）
     */
    virtual void prepare(double sampleRate, int maxBlockSize) = 0;

    /**
     * 清零所有内部状态（延迟线、滤波器状态等），不释放内存。
     * 在用户切换模式或 DAW transport 复位时调用。
     */
    virtual void reset() = 0;

    // ========================================================================
    // 音频处理
    // ========================================================================

    /**
     * 处理一个音频块。这是 DSP 的核心入口。
     *
     * @param buffer  输入/输出音频缓冲区（in-place 处理，即输入和输出共用同一块内存）
     *                buffer 的通道数 = 2（立体声）
     *                buffer 的采样点数 <= maxBlockSize
     * @param midiMessages  当前块内的 MIDI 消息（用于音高控制等）
     * @param sidechainBuffer  可选的侧链输入缓冲区（Vocoder 模式需要 modulator 信号）。
     *                         nullptr 表示没有侧链输入。缓冲区为 const，不会被修改。
     */
    virtual void process(juce::AudioBuffer<float>& buffer,
                         juce::MidiBuffer& midiMessages,
                         const juce::AudioBuffer<float>* sidechainBuffer = nullptr) = 0;

    // ========================================================================
    // 延迟报告（用于 crossfade 延迟补偿）
    // ========================================================================

    /**
     * 返回该效果模式引入的处理延迟（单位：采样点数）。
     * Resochord / Physical / Vocoder = 0，SpectralTonalizer = FFT size。
     * PluginProcessor 用这个值来做 A/B crossfade 的延迟对齐。
     */
    virtual int getLatencySamples() const { return 0; }

    /**
     * 返回效果尾音的标称时长（单位：秒），供宿主安排离线渲染（bounce）的
     * 追加长度。默认 0（无尾音）；共鸣器类子类必须报告有意义的值，
     * 否则宿主会在尾音中途截断渲染。
     */
    virtual float getTailTimeSeconds() const { return 0.0f; }

protected:
    // 子类可以直接访问的公共状态
    double currentSampleRate = 44100.0;
    int currentBlockSize = 512;
};
