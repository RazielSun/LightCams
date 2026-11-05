<#
Tools/lc_perf_compare_win64.ps1 - compare the last LightCams bench JSON (Saved\LightCams\perf in the project)
with this host's baseline and the plugin's ceilings. The Win64 twin of Tools/lc_perf_compare.sh; both run
Tools\lib\lc_perf_compare.py.

    powershell -ExecutionPolicy Bypass -File Plugins\LightCams\Tools\lc_test_win64.ps1 LightCams.Perf
    powershell -ExecutionPolicy Bypass -File Plugins\LightCams\Tools\lc_perf_compare_win64.ps1 [-Update] [-Strict]

The baseline is Fixtures\perf\baseline-<computer name, lower case>.json; -Baseline names another file.

Exit codes: 0 clean; 1 strict regression or ceiling violation; 2 usage or setup failure (no results, no baseline).
#>
[CmdletBinding()]
param(
	[string] $Project,
	[string] $Baseline,
	[switch] $Update,
	[switch] $Strict
)

trap { [Console]::Error.WriteLine("ERROR: $($_.InvocationInfo.ScriptName):$($_.InvocationInfo.ScriptLineNumber): $_"); exit 2 }
. (Join-Path $PSScriptRoot 'lib\lc_env_win64.ps1')

$Ctx = Resolve-LcProject $Project
if (-not $Ctx) { exit 2 }
$Python = Get-LcPython $env:UE_ROOT
if (-not $Python) { Write-LcError 'Python 3.8+ is required (python, py -3, or set UE_ROOT for the engine''s own).'; exit 2 }

$Extra = @()
if ($Baseline) { $Extra += @('--baseline', $Baseline) }
if ($Update) { $Extra += '--update' }
if ($Strict) { $Extra += '--strict' }
$PyArgs = $Python.Args
& $Python.Exe @PyArgs -I (Join-Path $PSScriptRoot 'lib\lc_perf_compare.py') $Ctx.ProjectRoot $Ctx.PluginDir @Extra
exit $LASTEXITCODE
