# Resochord 端点优化 · 2026-11-12

## 定位与分项复测

同一 Release VST3 上，关闭 Buzz 后三个端点的耗时为原重负载预设的 0.554–0.636 倍。此消融定位 Buzz 路径的成本。测试预设中的 Buzz 保持开启。 [端点消融与四轮数据](resochord-endpoint-profile.json)

1. 环形读点的常见情况使用连续索引，三个触边位置保留原寻址。插值多项式与算术顺序保持，19 组实际 VST3 输出逐位相同。六组固定端点中位耗时为上一版的 0.982–0.997 倍。 [独立 ABBA](resochord-contiguous-read.json)
2. Shimmer 非零时两个声道分别读取自身相位。共享缓存只服务同相读点。这项改动与前一项叠加，单独对前一构建为 0.964–0.977 倍。20 组实际 VST3 输出逐位相同，新增 Buzz、Shimmer、拾音位置自动化。 [独立 ABBA](resochord-shimmer-cache.json)

## 对系统 0.6.24 的正式 CPU 复测

48 kHz、128 样本、立体声、Blend=0、Mix=100%，同逻辑核两轮 ABBA。单位为稳态回调墙钟耗时，每组取四轮中位耗时的中位数。

| Model Position | Softness 0 | Softness 1 |
|---|---:|---:|
| 0 · Harmonic | 0.1188 → 0.0800 ms (0.674×) | 0.1106 → 0.0664 ms (0.601×) |
| 0.5 | 0.2418 → 0.0866 ms (0.358×) | 0.2276 → 0.0726 ms (0.319×) |
| 1 · Negative | 0.1184 → 0.0869 ms (0.734×) | 0.1112 → 0.0729 ms (0.656×) |
| 1.5 | 0.2463 → 0.0920 ms (0.374×) | 0.2308 → 0.0766 ms (0.332×) |
| 2 · Dispersion | 0.1184 → 0.0806 ms (0.681×) | 0.1118 → 0.0673 ms (0.601×) |

Dispersion 端点 p99 在 Softness 0 下为 0.8150 → 0.7797 ms，在 Softness 1 下为 0.7933 → 0.7517 ms。p99 原始轮次均保留。四组中点通过 0.50× 门槛，六组端点高于门槛。 [配对计时、p99 与声音锚点](resochord-endpoints-vs-0624.json)

最终 Release 构建通过 CTest 9/9 和 pluginval strictness 10。优化保留在源码主线。系统 VST3 作为冻结基准继续用于对照。原始 manifest、WAV、回调耗时与候选构建归档在 artifacts 下对应的试验目录。
