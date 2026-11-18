<#
.SYNOPSIS
  Mirrors a plugin (and its bridge plugins) into host projects, builds their editor targets and runs automation specs (Win64).

.DESCRIPTION
  One file, identical in every plugin repository (AniMantis, AniMantisNodeLang, Capabilities, DirectorLab, LightCams,
  NodeLangPlugin, NodeLangPCG). The plugin comes from the repository's .uplugin and selects the default hosts and filters
  from the manifest below. Prints one row per host and filter: passed / total specs. Exit code 0 only when every build
  succeeded and every selected spec passed (and at least one ran).

  - Sync: robocopy /MIR of the repository into <Host>\Plugins\<Plugin>, plus the manifest's companions (bridge plugins
    and samples) into hosts that already carry them. Every copied file gets the current time, so UBT never skips a
    changed file whose source timestamp is older than the host's build products.
  - Locks (D:\Developer\tmp\hostlocks): one lock per host for sync + build + test, and one global 'UBT' lock around each
    build (two UBT runs at once fail on %LOCALAPPDATA%\UnrealBuildTool\Log.txt, even across engines).
  - Filters are anchored ('^DirectorLab.'), so 'NodeLang.' no longer runs 'AniMantisNodeLang.*' and 'DirectorLab.' no
    longer runs 'TopDownGame.DirectorLab.*'.

  Logs: D:\Developer\tmp\<Plugin>\tests\<host>_<filter>.log and build_<host>.log.

.EXAMPLE
  powershell -ExecutionPolicy Bypass -File Tools\tests_win64.ps1
  powershell -ExecutionPolicy Bypass -File Tools\tests_win64.ps1 -Hosts TopDownGame -Filter ^DirectorLab.Runtime.Sequence -NoSync
  powershell -ExecutionPolicy Bypass -File Tools\tests_win64.ps1 -SyncOnly -Hosts TopDownGame,NodeLangHost
#>
param(
	[string[]] $Hosts = @(),
	[string[]] $Filter = @(),
	[switch] $NoSync,
	[switch] $NoBuild,
	[switch] $SyncOnly,
	[string] $Extra = '',
	[string] $LogRoot = '',
	[string] $Owner = '',
	[int] $LockWaitMinutes = 90
)
$ErrorActionPreference = 'Stop'
# powershell -File passes "-Hosts A,B" as one string: split every element on commas.
$Hosts = @($Hosts | ForEach-Object { $_ -split ',' } | Where-Object { $_ })
$Filter = @($Filter | ForEach-Object { $_ -split ',' } | Where-Object { $_ })
$Repo = Split-Path -Parent $PSScriptRoot
$UPlugin = Get-ChildItem "$Repo\*.uplugin" | Select-Object -First 1
if (-not $UPlugin) { throw "no .uplugin in $Repo" }
$Plugin = $UPlugin.BaseName
$Projects = 'D:\Developer\projects'
$LockDir = 'D:\Developer\tmp\hostlocks'
if (-not $Owner) { $Owner = "$Plugin-$PID" }

$Engines = @{ '5.6' = 'D:\WORK\UE_5.6'; '5.7' = 'D:\WORK\UE_5.7'; '5.8' = 'E:\WORK2\UE_5.8' }
$HostTable = [ordered]@{
	TopDownGame     = @{ Ver = '5.8'; Target = 'TopDownGameEditor' }
	ThirdPersonGame = @{ Ver = '5.8'; Target = 'ThirdPersonGameEditor' }
	FirstPersonGame = @{ Ver = '5.8'; Target = 'FirstPersonGameEditor' }
	LyraStarterGame = @{ Ver = '5.8'; Target = 'LyraEditor' }
	NodeLangHost    = @{ Ver = '5.8'; Target = 'NodeLangHostEditor'; Dir = 'NodeLang\ue\NodeLangHost' }
	FirstPerson56   = @{ Ver = '5.6'; Target = 'FirstPerson56Editor' }
	ThirdPerson57   = @{ Ver = '5.7'; Target = 'ThirdPerson57Editor' }
}

# ---- Manifest ----------------------------------------------------------------------------------------------------------
# Repo: folder under projects\. Exclude: extra robocopy /XD dirs. Companions: other manifest plugins (or 'Src=>Name'
# samples) mirrored too, into hosts that already have them. Hosts / Filters: defaults ('*' applies to every host).
$Common = @('.git', 'Binaries', 'Intermediate', 'Saved', 'node_modules', 'out')
# Host specs that run without parameters (the other AniMantisHost.Adoption specs are opt-in: without their -AniMantisHost* argument they time out).
$AniMantisHostSpecs = '^AniMantisHost.Sequencer+^AniMantisHost.Adoption.FAniMantisHostAdoptionSpec.PlayerMeshesRunOnTheirGraphsAndRelease+^AniMantisHost.Adoption.FAniMantisHostAdoptionSpec.EndsPlayWhileAdopted'
$Manifest = @{
	DirectorLab       = @{ Repo = 'DirectorLab'; Companions = @('DirectorLabCapabilities'); Hosts = @('TopDownGame')
	                       Filters = @{ TopDownGame = @('^DirectorLab.', '^TopDownGame.DirectorLab.|-DirLabNoStrategyAuto') } }
	# Lyra's default map is the front end (no pawn to adopt): its host specs run on a ShooterMaps level. The AniMantis.Net
	# specs (a new empty map) get the shooter experience (heroes on ABP_Mannequin_Base); Lyra's CommonUI ensures on a
	# second local player in automation, so split-screen is skipped there.
	AniMantis         = @{ Repo = 'AniMantis'; Companions = @('AniMantisNodeLang')
	                       Hosts = @('TopDownGame', 'ThirdPersonGame', 'FirstPersonGame', 'LyraStarterGame', 'NodeLangHost', 'FirstPerson56', 'ThirdPerson57')
	                       Filters = @{ '*' = @('^AniMantis.'); NodeLangHost = @('^AniMantis.', '^AniMantisNodeLang.')
	                                    ThirdPersonGame = @('^AniMantis.', $AniMantisHostSpecs)
	                                    LyraStarterGame = @('^AniMantis.|-Experience=B_ShooterGame_Elimination -AniMantisNetNoSplitScreen', "$AniMantisHostSpecs|-AniMantisHostMap=/ShooterMaps/Maps/L_Convolution_Blockout -AniMantisHostAllowBlueprintErrors") } }
	AniMantisNodeLang = @{ Repo = 'AniMantisNodeLang'; Hosts = @('NodeLangHost', 'TopDownGame')
	                       Filters = @{ '*' = @('^AniMantisNodeLang.'); TopDownGame = @('^AniMantisNodeLang.', '^AniMantis.') } }
	NodeLang          = @{ Repo = 'NodeLangPlugin'; Companions = @('AniMantisNodeLang', 'NodeLangPCG'); Hosts = @('TopDownGame', 'NodeLangHost')
	                       Filters = @{ TopDownGame = @('^NodeLang.', '^DirectorLab.', '^TopDownGame.DirectorLab.|-DirLabNoStrategyAuto'); NodeLangHost = @('^NodeLang.', '^AniMantisNodeLang.') } }
	# No automation specs: NodeLangPCG is checked by its commandlet (-run=NodeLangPCG -Mode=roundtrip); the build is the gate here.
	NodeLangPCG       = @{ Repo = 'NodeLangPCG'; Hosts = @('NodeLangHost'); Filters = @{ '*' = @('^NodeLang.') } }
	LightCams         = @{ Repo = 'LightCams'; Hosts = @('TopDownGame', 'ThirdPersonGame', 'FirstPersonGame', 'LyraStarterGame', 'FirstPerson56', 'ThirdPerson57')
	                       Filters = @{ '*' = @('^LightCams.', '^LightCamsHost.')
	                                    TopDownGame = @('^LightCams.', '^LightCamsHost.', '^TopDownGame.LightCams')
	                                    ThirdPersonGame = @('^LightCams.', '^LightCamsHost.', '^ThirdPersonGame.LightCams')
	                                    FirstPersonGame = @('^LightCams.', '^LightCamsHost.', '^FirstPersonGame.LightCams')
	                                    LyraStarterGame = @('^LightCams.|-LightCamsNetAllowHostEnsures', '^LightCamsHost.|-LightCamsHostMap=/ShooterMaps/Maps/L_Expanse -LightCamsHostAllowBlueprintErrors', '^LyraGame.LightCams') } }
	# Bridge DirectorLab staging -> Capabilities blocks (5.8 hosts with both plugins).
	DirectorLabCapabilities = @{ Repo = 'DirectorLabCapabilities'; Hosts = @('TopDownGame'); Filters = @{ '*' = @('^DirectorLabCapabilities.') } }
	# The demo hosts carry game code on the plugin; the 5.8 hosts get the probe sample.
	Capabilities      = @{ Repo = 'Capabilities'; Exclude = @('Tools', 'Samples'); ExcludeFiles = @('.gitignore')
	                       Companions = @('Samples\CapabilitiesProbe=>CapabilitiesProbe')
	                       Hosts = @('FirstPerson56', 'ThirdPerson57', 'TopDownGame', 'ThirdPersonGame', 'FirstPersonGame', 'LyraStarterGame')
	                       Filters = @{ '*' = @('^Capabilities.') } }
}
$Cfg = $Manifest[$Plugin]
if (-not $Cfg) { throw "no manifest entry for plugin $Plugin" }
if ($Hosts.Count -eq 0) { $Hosts = $Cfg.Hosts }
if (-not $LogRoot) { $LogRoot = "D:\Developer\tmp\$Plugin\tests" }
New-Item -ItemType Directory -Force $LogRoot, $LockDir | Out-Null

function Get-HostDir([string] $Name) { $D = $HostTable[$Name].Dir; if ($D) { "$Projects\$D" } else { "$Projects\$Name" } }
function Get-UProject([string] $Name) { (Get-ChildItem "$(Get-HostDir $Name)\*.uproject" | Select-Object -First 1).FullName }

# ---- Locks -------------------------------------------------------------------------------------------------------------
function Lock-Acquire([string] $Name) {
	$Lock = Join-Path $LockDir "$Name.lock"
	$Deadline = (Get-Date).AddMinutes($LockWaitMinutes)
	while ($true) {
		try {
			$S = [IO.File]::Open($Lock, [IO.FileMode]::CreateNew, [IO.FileAccess]::Write)
			$B = [Text.Encoding]::UTF8.GetBytes("$Owner $(Get-Date -Format s)"); $S.Write($B, 0, $B.Length); $S.Close(); return
		} catch {
			# A lock older than 3 hours, or one whose owner process is gone, is stale.
			$Held = (Get-Content $Lock -Raw -ErrorAction SilentlyContinue)
			$Stale = (Test-Path $Lock) -and ((Get-Date) - (Get-Item $Lock).LastWriteTime).TotalHours -gt 3
			if ($Held -match '-(\d+) ' -and -not (Get-Process -Id $Matches[1] -ErrorAction SilentlyContinue)) { $Stale = $true }
			if ($Stale) { Remove-Item $Lock -Force -ErrorAction SilentlyContinue; continue }
			if ((Get-Date) -gt $Deadline) { throw "lock $Name held by $Held (waited $LockWaitMinutes min)" }
			Start-Sleep -Seconds 15
		}
	}
}
function Lock-Release([string] $Name) {
	$Lock = Join-Path $LockDir "$Name.lock"
	if ((Test-Path $Lock) -and ((Get-Content $Lock -Raw) -like "$Owner *")) { Remove-Item $Lock -Force }
}

# ---- Sync --------------------------------------------------------------------------------------------------------------
function Sync-Tree([string] $From, [string] $To, [string[]] $XD, [string[]] $XF) {
	$Log = [IO.Path]::GetTempFileName()
	$A = @($From, $To, '/MIR', '/FP', '/NDL', '/NJH', '/NJS', '/NP', "/UNILOG:$Log", '/XD') + $XD
	if ($XF) { $A += '/XF'; $A += $XF }
	robocopy @A | Out-Null
	$Code = $LASTEXITCODE
	if ($Code -ge 8) { Remove-Item $Log -ErrorAction SilentlyContinue; throw "robocopy $From -> $To failed ($Code)" }
	# robocopy keeps source timestamps: touch every copied file in the destination (never the source tree).
	$Now = Get-Date; $FromRoot = (Resolve-Path -LiteralPath $From).Path.TrimEnd('\'); $ToRoot = $To.TrimEnd('\')
	Get-Content $Log | Where-Object { $_ -match '(New File|Newer|Older|Changed)\s+\d+\s+(.+)$' } | ForEach-Object {
		$Src = $Matches[2].Trim()
		if ($Src.StartsWith($FromRoot, [StringComparison]::OrdinalIgnoreCase)) {
			$Copy = $ToRoot + $Src.Substring($FromRoot.Length)
			try { if (Test-Path -LiteralPath $Copy) { (Get-Item -LiteralPath $Copy -Force).LastWriteTime = $Now } } catch {}
		}
	}
	Remove-Item $Log -ErrorAction SilentlyContinue
	# Stale UHT output after a sync makes UBT skip header generation.
	Remove-Item -Recurse -Force "$To\Intermediate\Build\Win64\UnrealEditor\Inc" -ErrorAction SilentlyContinue
}
function Sync-One([string] $HostName, [string] $Name, [string] $Src, [string[]] $XD, [string[]] $XF) {
	$Dst = "$(Get-HostDir $HostName)\Plugins\$Name"
	Sync-Tree $Src $Dst ($Common + $XD) (@('*.vsix') + $XF)
}
function Sync-Host([string] $Name) {
	Sync-One $Name $Plugin $Repo $Cfg.Exclude $Cfg.ExcludeFiles
	foreach ($C in @($Cfg.Companions)) {
		if (-not $C) { continue }
		if ($C -match '^(.+)=>(.+)$') { $Src = Join-Path $Repo $Matches[1]; $CName = $Matches[2]; $XD = @(); $XF = @() }
		else { $M = $Manifest[$C]; $Src = "$Projects\$($M.Repo)"; $CName = $C; $XD = $M.Exclude; $XF = $M.ExcludeFiles }
		# Companions go only where the host already has them (a bridge is a host decision, not the tool's).
		if (Test-Path "$(Get-HostDir $Name)\Plugins\$CName") { Sync-One $Name $CName $Src $XD $XF; Write-Host "  $Name + $CName" }
	}
}

function Assert-NoEditor([string] $Name) {
	$U = Get-UProject $Name
	$Busy = Get-CimInstance Win32_Process -Filter "Name like 'UnrealEditor%'" | Where-Object { $_.CommandLine -and $_.CommandLine -like "*$U*" }
	if ($Busy) { throw "an editor is running on $Name (pid $($Busy.ProcessId -join ',')): close it first (DLL lock)" }
}

function Build-Host([string] $Name) {
	$H = $HostTable[$Name]; $Engine = $Engines[$H.Ver]
	$Log = "$LogRoot\build_$Name.log"
	Lock-Acquire 'UBT'
	try {
		for ($Try = 1; $Try -le 40; ++$Try) {
			cmd /c "`"$Engine\Engine\Build\BatchFiles\Build.bat`" $($H.Target) Win64 Development -Project=`"$(Get-UProject $Name)`" -WaitMutex -NoHotReloadFromIDE > `"$Log`" 2>&1"
			$Code = $LASTEXITCODE
			# A UBT started outside these locks (IDE, another tool) holds Log.txt: wait and retry.
			if ($Code -ne 0 -and (Select-String -Path $Log -Pattern 'being used by another process|conflicting instance' -Quiet)) {
				Write-Host "  $Name build: another UBT is running, retry $Try in 30 s"; Start-Sleep -Seconds 30; continue
			}
			break
		}
	} finally { Lock-Release 'UBT' }
	$Errs = @(Select-String -Path $Log -Pattern 'error C\d|error LNK|: error |Result: Failed' | Select-Object -First 10)
	foreach ($E in $Errs) { Write-Host ('  ' + $E.Line.Trim()) }
	return $Code
}

function Invoke-Specs([string] $Name, [string] $F) {
	# "Filter|-Arg -Arg2": extra command-line arguments for this filter only.
	$Parts = $F.Split('|', 2); $F = $Parts[0]; $FilterExtra = if ($Parts.Count -gt 1) { $Parts[1] } else { '' }
	$H = $HostTable[$Name]; $Engine = $Engines[$H.Ver]
	$Log = "$LogRoot\${Name}_$($F -replace '[^A-Za-z0-9]', '_').log"
	Remove-Item $Log -ErrorAction SilentlyContinue
	cmd /c "`"$Engine\Engine\Binaries\Win64\UnrealEditor-Cmd.exe`" `"$(Get-UProject $Name)`" -ExecCmds=`"Automation RunTests $F;Quit`" -unattended -nopause -nosplash -nullrhi -NoSound -log -abslog=`"$Log`" $Extra $FilterExtra > NUL 2>&1"
	$Exit = $LASTEXITCODE
	$Pass = @(Select-String -Path $Log -Pattern 'Test Completed\. Result=\{Success\}' -ErrorAction SilentlyContinue).Count
	$Fail = @(Select-String -Path $Log -Pattern 'Test Completed\. Result=\{(Fail|Error)' -ErrorAction SilentlyContinue)
	return [pscustomobject]@{ Host = $Name; Filter = $F; Pass = $Pass; Fail = $Fail.Count; Exit = $Exit; Log = $Log
		Failed = @($Fail | ForEach-Object { if ($_.Line -match 'Path=\{([^}]*)\}') { $Matches[1] } else { $_.Line.Trim() } }) }
}

$Rows = @(); $Bad = $false
foreach ($Name in $Hosts) {
	if (-not $HostTable.Contains($Name)) { throw "unknown host $Name (known: $($HostTable.Keys -join ', '))" }
	if (-not (Test-Path "$(Get-HostDir $Name)\Plugins\$Plugin")) { Write-Host "$Name has no Plugins\$Plugin, skipped"; continue }
	Lock-Acquire $Name
	try {
		Assert-NoEditor $Name
		if (-not $NoSync) { Sync-Host $Name; Write-Host "$Name synced" }
		if ($SyncOnly) { continue }
		if (-not $NoBuild) {
			$B = Build-Host $Name
			Write-Host "$Name build exit=$B"
			if ($B -ne 0) { $Rows += [pscustomobject]@{ Host = $Name; Filter = '(build)'; Pass = 0; Fail = 1; Exit = $B; Log = "$LogRoot\build_$Name.log"; Failed = @('build failed') }; $Bad = $true; continue }
		}
		$Fs = if ($Filter.Count) { $Filter } elseif ($Cfg.Filters.Contains($Name)) { $Cfg.Filters[$Name] } else { $Cfg.Filters['*'] }
		foreach ($F in $Fs) {
			$R = Invoke-Specs $Name $F
			$Rows += $R
			Write-Host ("{0} [{1}] {2} / {3}{4}" -f $Name, $F, $R.Pass, ($R.Pass + $R.Fail), $(if ($R.Fail) { '  FAIL' } else { '' }))
			foreach ($X in ($R.Failed | Select-Object -First 20)) { Write-Host "    - $X" }
			if ($R.Fail -gt 0 -or ($R.Pass + $R.Fail) -eq 0) { $Bad = $true }
		}
	} finally { Lock-Release $Name }
}
if ($SyncOnly) { exit 0 }
Write-Host ''
Write-Host '--- summary'
$Rows | Format-Table Host, @{ L = 'Filter'; E = { if ($_.Filter.Length -gt 60) { $_.Filter.Substring(0, 57) + '...' } else { $_.Filter } } }, Pass, Fail, Exit -AutoSize | Out-String -Width 200 | Write-Host
if ($Bad) { Write-Host 'RESULT: FAIL'; exit 1 }
Write-Host 'RESULT: PASS'
exit 0
