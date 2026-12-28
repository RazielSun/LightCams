<#
Tools/lc_build_win64.ps1 - build the host project's editor (default) or game target on Win64 with UnrealBuildTool,
before lc_test_win64.ps1. No .sh twin: on Linux the host project's own build script plays this role.

    powershell -ExecutionPolicy Bypass -File Plugins\LightCams\Tools\lc_build_win64.ps1
    powershell -ExecutionPolicy Bypass -File Plugins\LightCams\Tools\lc_build_win64.ps1 -Target Game -Configuration Shipping
    powershell -ExecutionPolicy Bypass -File Plugins\LightCams\Tools\lc_build_win64.ps1 -Project D:\MyGame\MyGame.uproject

The target is <ProjectName>Editor (or <ProjectName> for -Target Game). A project renamed from a template keeps
the template's target names (Lyra: LyraEditor): when Source\ has no such .Target.cs but exactly one of that kind,
that one is built; otherwise pass -TargetName. Extra arguments go to UBT unchanged.

No editor may be running for this project (it holds the DLLs). UBT can exit 0 without building, so the verdict
is the `Result: Succeeded` line. Two UBT runs at once fail on the shared UnrealBuildTool\Log.txt, even across
engines: build one project at a time. Full output: Saved\Logs\lc_build_<Target>_<Configuration>.log.

Exit codes: 0 `Result: Succeeded`; 1 compile or link failure; 2 usage, project, engine or a running editor.
#>
[CmdletBinding()]
param(
	[string] $Project,
	[ValidateSet('Editor', 'Game')]
	[string] $Target = 'Editor',
	[string] $Configuration = 'Development',
	[string] $TargetName,
	[Parameter(ValueFromRemainingArguments = $true)]
	[string[]] $ExtraArgs = @()
)

trap { [Console]::Error.WriteLine("ERROR: $($_.InvocationInfo.ScriptName):$($_.InvocationInfo.ScriptLineNumber): $_"); exit 2 }
. (Join-Path $PSScriptRoot 'lib\lc_env_win64.ps1')

$Ctx = Resolve-LcProject $Project
if (-not $Ctx) { exit 2 }
if (-not (Resolve-LcEngine $Ctx)) { exit 2 }
if (-not (Assert-LcNoEditor $Ctx)) { exit 2 }

if (-not $TargetName) {
	$TargetName = if ($Target -eq 'Editor') { "$($Ctx.Name)Editor" } else { $Ctx.Name }
	$SourceDir = Join-Path $Ctx.ProjectRoot 'Source'
	if (-not (Test-Path -LiteralPath (Join-Path $SourceDir "$TargetName.Target.cs"))) {
		$Kind = @(Get-ChildItem -LiteralPath $SourceDir -Filter '*.Target.cs' -ErrorAction SilentlyContinue |
			ForEach-Object { $_.Name -replace '\.Target\.cs$', '' } |
			Where-Object { if ($Target -eq 'Editor') { $_ -like '*Editor' } else { $_ -notmatch '(Editor|Server|Client)$' } })
		if ($Kind.Count -eq 1) { $TargetName = $Kind[0] }
	}
}
$LogDir = Join-Path $Ctx.ProjectRoot 'Saved\Logs'
New-Item -ItemType Directory -Force -Path $LogDir | Out-Null
$Log = Join-Path $LogDir "lc_build_${Target}_$Configuration.log"

Write-Host "Building $TargetName Win64 $Configuration..."
$Status = (Invoke-LcLogged $Ctx.BuildBat (@($TargetName, 'Win64', $Configuration, "-Project=$($Ctx.UProject)", '-WaitMutex', '-NoHotReload') + $ExtraArgs) $Log).Status

$Matched = @(Select-String -LiteralPath $Log -Pattern ':\s+(fatal )?error [A-Z]+\d+|note: see declaration|^\s*Error:|ERROR:|Could not find definition for module|\(referenced via|^Result:' |
	Select-Object -First 40)
$Matched | ForEach-Object { Write-Host $_.Line }
if ($Status -eq 0 -and (Select-String -LiteralPath $Log -Pattern '^Result: Succeeded' -Quiet)) {
	Write-Host "PASS lc_build [$TargetName $Configuration]"
	exit 0
}
if (-not ($Matched | Where-Object { $_.Line -notmatch '^Result:' })) {
	Get-Content -LiteralPath $Log | Where-Object { $_.Trim() } | Select-Object -Last 15 | ForEach-Object { Write-Host "    $_" }
}
Write-Host "FAIL lc_build [$TargetName $Configuration] exit=$Status. Log: $Log"
exit 1
