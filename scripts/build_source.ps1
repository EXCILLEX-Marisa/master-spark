param(
    [string]$BuildDirectory = '',
    [string]$Generator = ''
)
$ErrorActionPreference = 'Stop'
$repoRoot = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..'))
if ($BuildDirectory -eq '') { $BuildDirectory = Join-Path $repoRoot 'build/master-spark' }
$arguments = @('-S', $repoRoot, '-B', $BuildDirectory,
    '-DBUILD_TESTING=ON', '-DTONAL_BUILD_LEGACY_FLAGSHIP=OFF',
    '-DTONAL_COPY_PLUGIN_AFTER_BUILD=OFF')
if ($Generator -ne '') { $arguments += @('-G', $Generator, '-A', 'x64') }
& cmake @arguments
if ($LASTEXITCODE -ne 0) { throw 'Source package configuration failed' }
& cmake --build $BuildDirectory --config Release --parallel 2 --target `
    MiawyResonator_VST3 MiawyResonator_Standalone DualResonatorContractTest `
    ResochordEngineTest ModalSynthEngineTest SingleEffectHostTest `
    ResochordStringContractTest ResonatorUiContractTest `
    ResonatorMaturityContractTest ResonatorResearchTest
if ($LASTEXITCODE -ne 0) { throw 'Source package build failed' }
& ctest --test-dir $BuildDirectory -C Release --output-on-failure `
    --output-junit (Join-Path $BuildDirectory 'Testing/source-package.xml')
if ($LASTEXITCODE -ne 0) { throw 'Source package acceptance failed' }
Write-Host "Built and tested MASTER SPARK in $BuildDirectory"
