<#
Tools/lc_test_win64.ps1 - run the LightCams automation tests headlessly. The Win64 twin of Tools/lc_test.sh:
same filter, report directory, verdict script and exit codes.

    powershell -ExecutionPolicy Bypass -File Plugins\LightCams\Tools\lc_test_win64.ps1
    powershell -ExecutionPolicy Bypass -File Plugins\LightCams\Tools\lc_test_win64.ps1 LightCams.Perf
    powershell -ExecutionPolicy Bypass -File Plugins\LightCams\Tools\lc_test_win64.ps1 -Standalone -Project D:\MyGame

    <filter>      automation test path prefix, default "LightCams."; "LightCamsHost." is the PIE drop-in smoke
    -EditorArgs   extra editor arguments: -LightCamsHostMap=<map> -LightCamsHostRig=<rig> -LightCamsHostTimeout=<s>
    -Standalone   skip the project's Tools\run_tests_win64.ps1 even when it exists

With a project Tools\run_tests_win64.ps1 this delegates to it and returns its exit code unchanged. Otherwise it
runs `Automation RunTests <filter>, Automation Quit,` in a fresh Saved\LightCams\automation (deleted first so a
stale report never reads as a pass) and judges it with Tools\lib\lc_test_report.py, the file lc_test.sh runs.
Full output: Saved\Logs\lc_test.log. Build the editor target first (Tools\lc_build_win64.ps1).

The trailing comma in -ExecCmds is load-bearing: it splits on commas, so a filter may not contain one. The
editor may not exit after the tests: the run has a hard timeout (LC_TEST_TIMEOUT, default 900 s); on expiry
the process tree is killed by PID and the result is exit 3, never a pass.

Exit codes: 0 every executed test passed; 1 a test failed or none ran; 2 usage, project or engine failure;
3 timeout, crash or an incomplete run.
#>
[CmdletBinding()]
param(
	[Parameter(Position = 0)]
	[string] $Filter = 'LightCams.',
	[string] $Project,
	[switch] $Standalone,
	# Extra editor arguments, e.g. -LightCamsHostMap=/Game/Maps/L_Arena for the LightCamsHost. smoke.
	[string[]] $EditorArgs = @()
)

trap { [Console]::Error.WriteLine("ERROR: $($_.InvocationInfo.ScriptName):$($_.InvocationInfo.ScriptLineNumber): $_"); exit 2 }
. (Join-Path $PSScriptRoot 'lib\lc_env_win64.ps1')

if (-not $Filter) { Write-LcError 'empty filter.'; exit 2 }
if ($Filter.Contains(',')) { Write-LcError 'filter must not contain a comma: -ExecCmds splits on it.'; exit 2 }
if ($Filter -match '[\r\n"]') { Write-LcError 'filter must not contain a newline, carriage return or double quote.'; exit 2 }

$Ctx = Resolve-LcProject $Project
if (-not $Ctx) { exit 2 }

$ProjectRunner = Join-Path $Ctx.ProjectRoot 'Tools\run_tests_win64.ps1'
if (-not $Standalone -and (Test-Path -LiteralPath $ProjectRunner -PathType Leaf)) {
	& powershell -NoProfile -ExecutionPolicy Bypass -File $ProjectRunner $Filter
	exit $LASTEXITCODE
}
if (-not (Resolve-LcEngine $Ctx)) { exit 2 }

$ReportDir = Join-Path $Ctx.ProjectRoot 'Saved\LightCams\automation'
$LogDir = Join-Path $Ctx.ProjectRoot 'Saved\Logs'
$Log = Join-Path $LogDir 'lc_test.log'
if (Test-Path -LiteralPath $ReportDir) {
	$Item = Get-Item -LiteralPath $ReportDir -Force
	if (-not $Item.PSIsContainer -or ($Item.Attributes -band [IO.FileAttributes]::ReparsePoint)) {
		Write-LcError "$ReportDir is a link or not a directory; refusing to delete it."; exit 2
	}
	Remove-Item -LiteralPath $ReportDir -Recurse -Force -ErrorAction SilentlyContinue
}
New-Item -ItemType Directory -Force -Path $ReportDir, $LogDir -ErrorAction SilentlyContinue | Out-Null
if ((Test-Path -LiteralPath (Join-Path $ReportDir '*')) -or -not (Test-Path -LiteralPath $LogDir -PathType Container)) {
	Write-LcError 'cannot prepare report and log directories.'; exit 2
}

$Python = Get-LcPython $Ctx.UERoot
if (-not $Python) { Write-LcError 'Python 3.8+ is required to read the report.'; exit 2 }

Write-Host "Running tests [$Filter]..."
$TimeoutSeconds = if ($env:LC_TEST_TIMEOUT) { [int] $env:LC_TEST_TIMEOUT } else { 900 }
# `powershell -File` reads a leading dash as a parameter name, so LC_TEST_ARGS carries dashed editor arguments too.
if ($env:LC_TEST_ARGS) { $EditorArgs += @($env:LC_TEST_ARGS -split '\s+' | Where-Object { $_ }) }
# -stdout puts the completion markers the fallback verdict reads into the log on Windows.
$Run = Invoke-LcEditor $Ctx (@("-ReportExportPath=$ReportDir", '-unattended', '-nullrhi', '-nosplash', '-nopause', '-stdout',
	"-ExecCmds=Automation RunTests $Filter, Automation Quit,") + $EditorArgs) $Log $TimeoutSeconds

$PyArgs = $Python.Args
& $Python.Exe @PyArgs -I (Join-Path $PSScriptRoot 'lib\lc_test_report.py') (Join-Path $ReportDir 'index.json') $Log $Filter $Run.Status ([int] $Run.TimedOut)
exit $LASTEXITCODE
