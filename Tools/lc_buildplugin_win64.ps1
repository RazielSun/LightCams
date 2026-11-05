<#
Tools/lc_buildplugin_win64.ps1 - `RunUAT BuildPlugin -StrictIncludes`: the plugin built alone inside a generated
HostProject (editor Development, game Development and Shipping) with unity and PCH off. A pass proves that nothing
in the plugin needs the project it sits in. No .sh twin.

    powershell -ExecutionPolicy Bypass -File Tools\lc_buildplugin_win64.ps1 -Association 5.6 -OutDir D:\lcpkg56
    powershell -ExecutionPolicy Bypass -File Tools\lc_buildplugin_win64.ps1 -OutDir D:\lcpkga -TargetPlatforms Win64+Android

Engine: -Engine, else UE_ROOT, else the registration of -Association (default 5.8). Keep -OutDir short: UBT
paths beyond 260 characters break the package.

-OutDir is emptied by BuildPlugin itself, so it must be new, empty, or an earlier package of this plugin; anything
else is refused. Full UAT output: <OutDir>.log. A silently ignored -StrictIncludes looks exactly like a pass, so
UAT must log "Building with precompiled headers and unity disabled" or the run fails even when UAT exits 0.

Exit code: RunUAT's (0 success); 1 when UAT passed but strict mode was not confirmed; 2 when the engine or plugin is
not found, the output directory is unsafe, or an editor is running.
#>
[CmdletBinding()]
param(
	[string] $Plugin,
	[string] $OutDir = 'D:\lcpkg',
	[string] $Engine,
	[string] $Association = '5.8',
	[string] $TargetPlatforms = 'Win64'
)

if (-not $Plugin) { $Plugin = Join-Path (Split-Path $PSScriptRoot -Parent) 'LightCams.uplugin' }
trap { [Console]::Error.WriteLine("ERROR: $($_.InvocationInfo.ScriptName):$($_.InvocationInfo.ScriptLineNumber): $_"); exit 2 }
. (Join-Path $PSScriptRoot 'lib\lc_env_win64.ps1')

if (-not $Engine) { $Engine = Get-LcEngineRoot $Association }
$RunUAT = if ($Engine) { Join-Path $Engine 'Engine\Build\BatchFiles\RunUAT.bat' } else { $null }
if (-not $RunUAT -or -not (Test-Path -LiteralPath $RunUAT)) { Write-Host "ABORT: no RunUAT.bat for engine '$Engine' (pass -Engine or set UE_ROOT)"; exit 2 }
if (-not (Test-Path -LiteralPath $Plugin)) { Write-Host "ABORT: no .uplugin at '$Plugin'"; exit 2 }
$Plugin = (Resolve-Path -LiteralPath $Plugin).Path
$OutDir = [IO.Path]::GetFullPath($OutDir)

$PluginDir = Split-Path $Plugin -Parent
if ($OutDir.StartsWith($PluginDir, [StringComparison]::OrdinalIgnoreCase)) { Write-Host "ABORT: -OutDir '$OutDir' is inside the plugin"; exit 2 }
$PluginLeaf = Split-Path $Plugin -Leaf
$Ours = (Test-Path -LiteralPath (Join-Path $OutDir $PluginLeaf)) -or
	(Test-Path -LiteralPath (Join-Path $OutDir "HostProject\Plugins\$([IO.Path]::GetFileNameWithoutExtension($PluginLeaf))\$PluginLeaf"))
if ((Test-Path -LiteralPath $OutDir) -and (Get-ChildItem -LiteralPath $OutDir -Force | Select-Object -First 1) -and -not $Ours) {
	Write-Host "ABORT: -OutDir '$OutDir' is not empty and is not an earlier package of this plugin; BuildPlugin would empty it."
	exit 2
}

$Running = @(Get-Process UnrealEditor, UnrealEditor-Cmd -ErrorAction SilentlyContinue)
if ($Running.Count -gt 0) {
	Write-Host 'ABORT: an editor is running; close it first. PIDs:'
	$Running | Select-Object Id, ProcessName | Format-Table -AutoSize
	exit 2
}

$UatArgs = @('BuildPlugin', "-Plugin=$Plugin", "-Package=$OutDir", "-TargetPlatforms=$TargetPlatforms", '-StrictIncludes')
$Log = "$OutDir.log"
Write-Host ('UAT ARGS: ' + ($UatArgs -join ' '))
Write-Host "UAT LOG:  $Log"

$Start = Get-Date
$Code = (Invoke-LcLogged $RunUAT $UatArgs $Log).Status
$Elapsed = (Get-Date) - $Start

Select-String -CaseSensitive -LiteralPath $Log -Pattern ':\s+(fatal )?error( [A-Z]+\d+)?:?\s|note: see declaration|warning( C\d+)?:|BUILD (SUCCESSFUL|FAILED)|AutomationException' |
	Where-Object { $_.Line -notmatch 'warning( C\d+)?:' -or $_.Line -notmatch '[\\/]Engine[\\/]Source[\\/]' -or $_.Line -match 'Monolithic headers' } |
	Select-Object -First 40 | ForEach-Object { Write-Host $_.Line }
$Strict = Select-String -LiteralPath $Log -Pattern 'Building with precompiled headers and unity disabled' -Quiet

Write-Host ''
Write-Host ('EXIT={0}  STRICT={1}  ELAPSED={2:N0}s  PACKAGE={3}' -f $Code, [bool] $Strict, $Elapsed.TotalSeconds, $OutDir)
if ($Code -eq 0 -and -not $Strict) { Write-Host 'FAIL: UAT passed but never confirmed unity and PCH were off.'; exit 1 }
exit $Code
