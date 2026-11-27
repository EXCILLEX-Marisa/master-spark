param(
    [string]$BuildDirectory = '',
    [string]$Generator = '',
    [switch]$JuceOnly
)
$ErrorActionPreference = 'Stop'
$repoRoot = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..'))
if ($BuildDirectory -eq '') { $BuildDirectory = Join-Path $repoRoot 'build/master-spark' }
$arguments = @('-S', $repoRoot, '-B', $BuildDirectory,
    '-DBUILD_TESTING=ON', '-DTONAL_BUILD_LEGACY_FLAGSHIP=OFF',
    '-DTONAL_COPY_PLUGIN_AFTER_BUILD=OFF')
if ($JuceOnly) { $arguments += '-DMS_ENABLE_VISAGE=OFF' }
elseif ([Environment]::OSVersion.Platform -eq [PlatformID]::Win32NT) { $arguments += '-DMS_ENABLE_VISAGE=ON' }
if ($Generator -ne '') { $arguments += @('-G', $Generator, '-A', 'x64') }
& cmake @arguments
if ($LASTEXITCODE -ne 0) { throw 'Source package configuration failed' }
$targets = @('MiawyResonator_VST3', 'MiawyResonator_Standalone', 'DualResonatorContractTest',
    'ResochordEngineTest', 'ModalSynthEngineTest', 'SingleEffectHostTest', 'ResochordStringContractTest',
    'ResonatorUiContractTest', 'ResonatorMaturityContractTest', 'ResonatorResearchTest')
if (Select-String -LiteralPath (Join-Path $BuildDirectory 'CMakeCache.txt') -Pattern '^MS_ENABLE_VISAGE:BOOL=ON$' -Quiet) {
    $targets += 'MasterSparkVisageSnapshot', 'MasterSparkVisageKitTest'
}
& cmake --build $BuildDirectory --config Release --parallel 2 --target @targets
if ($LASTEXITCODE -ne 0) { throw 'Source package build failed' }
& ctest --test-dir $BuildDirectory -C Release --output-on-failure `
    --output-junit (Join-Path $BuildDirectory 'Testing/source-package.xml')
if ($LASTEXITCODE -ne 0) { throw 'Source package acceptance failed' }
Write-Host "Built and tested MASTER SPARK in $BuildDirectory"
