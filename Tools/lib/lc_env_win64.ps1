# Tools/lib/lc_env_win64.ps1 - project, engine and process helpers shared by Tools\lc_*_win64.ps1.
# The Win64 twin of Tools/lib/lc_env.sh, adapted from AdamskAI Tools/lib/adsk_env_win64.ps1 (same author, MIT).
# Dot-sourced, never executed. Windows PowerShell 5.1 and PowerShell 7 both work.
#
#   . (Join-Path $PSScriptRoot 'lib\lc_env_win64.ps1')
#   $Ctx = Resolve-LcProject $Project;  if (-not $Ctx) { exit 2 }
#   if (-not (Resolve-LcEngine $Ctx)) { exit 2 }
#
# The context carries PluginDir, UProject, ProjectRoot, Name, then UERoot, EditorCmd, BuildBat and RunUAT.
# Every failure writes `ERROR: ...` and the caller exits 2, as the bash scripts do.
#
# PROJECT: the explicit -Project, else the Git worktree root, else the nearest ancestor of the plugin, each
# holding exactly one .uproject. ENGINE: UE_ROOT, else the .uproject EngineAssociation looked up in
# HKCU:\Software\Epic Games\Unreal Engine\Builds, then HKLM:\SOFTWARE\EpicGames\Unreal Engine\<association>.
# The registry keeps entries for deleted engines, so the editor executable itself is what proves an engine.
#
# WINDOWS POWERSHELL 5.1 TRAPS: a function returning a one-element or empty array returns the element or $null
# (wrap counted results in @(...)); `*>` writes UTF-16 and turns native stderr into error records, so native
# output goes through `cmd /c ... >log 2>&1` (Invoke-LcLogged); $PSScriptRoot is empty inside param() defaults.

Set-StrictMode -Version 2.0

$script:LcPluginDir = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path

function Write-LcError([string] $Message) { [Console]::Error.WriteLine("ERROR: $Message") }

function Get-LcSingleUProject([string] $Dir) {
	$Found = @(Get-ChildItem -LiteralPath $Dir -Filter '*.uproject' -File -ErrorAction SilentlyContinue)
	if ($Found.Count -eq 1) { return $Found[0].FullName }
	return $null
}

function Resolve-LcProject([string] $Explicit) {
	$UProject = $null
	if ($Explicit) {
		if ((Test-Path -LiteralPath $Explicit -PathType Leaf) -and $Explicit.EndsWith('.uproject')) {
			$UProject = (Resolve-Path -LiteralPath $Explicit).Path
		} elseif (Test-Path -LiteralPath $Explicit -PathType Container) {
			$UProject = Get-LcSingleUProject $Explicit
			if (-not $UProject) { Write-LcError "-Project '$Explicit' is a directory without exactly one .uproject."; return $null }
		} else {
			Write-LcError "-Project '$Explicit' is neither a .uproject file nor a directory."; return $null
		}
	} else {
		$Root = $null
		if (Get-Command git -ErrorAction SilentlyContinue) {
			$Root = & git -C $script:LcPluginDir rev-parse --show-toplevel 2>$null
			if ($LASTEXITCODE -ne 0) { $Root = $null }
		}
		if ($Root) { $UProject = Get-LcSingleUProject $Root }
		# A clone of the plugin itself is a Git root without a .uproject: keep walking up from the plugin.
		$Dir = Split-Path $script:LcPluginDir -Parent
		while (-not $UProject -and $Dir) {
			$UProject = Get-LcSingleUProject $Dir
			$Dir = Split-Path $Dir -Parent
		}
		if (-not $UProject) { Write-LcError 'no project found above the plugin; pass -Project.'; return $null }
	}
	return [pscustomobject]@{
		PluginDir   = $script:LcPluginDir
		UProject    = $UProject
		ProjectRoot = Split-Path $UProject -Parent
		Name        = [IO.Path]::GetFileNameWithoutExtension($UProject)
		UERoot      = $null
		EditorCmd   = $null
		BuildBat    = $null
		RunUAT      = $null
	}
}

# Engine root for an association, or $null. UE_ROOT always wins.
function Get-LcEngineRoot([string] $Association) {
	if ($env:UE_ROOT) { return $env:UE_ROOT.TrimEnd('\', '/') }
	if (-not $Association) { return $null }
	$Builds = Get-ItemProperty 'HKCU:\Software\Epic Games\Unreal Engine\Builds' -ErrorAction SilentlyContinue
	if ($Builds -and $Builds.PSObject.Properties[$Association]) { return $Builds.$Association.TrimEnd('\', '/') }
	$Installed = Get-ItemProperty "HKLM:\SOFTWARE\EpicGames\Unreal Engine\$Association" -ErrorAction SilentlyContinue
	if ($Installed -and $Installed.PSObject.Properties['InstalledDirectory']) {
		$Root = $Installed.InstalledDirectory.TrimEnd('\', '/')
		if (Test-Path -LiteralPath (Join-Path $Root 'Engine\Binaries\Win64\UnrealEditor-Cmd.exe')) { return $Root }
	}
	# A version like 5.6 may only be registered under a GUID: match Engine\Build\Build.version of each registered root.
	if ($Builds -and $Association -match '^(\d+)\.(\d+)$') {
		foreach ($Property in $Builds.PSObject.Properties) {
			if ($Property.Name -like 'PS*') { continue }
			$Version = Join-Path $Property.Value 'Engine\Build\Build.version'
			try { $Json = Get-Content -LiteralPath $Version -Raw -ErrorAction Stop | ConvertFrom-Json } catch { continue }
			if ("$($Json.MajorVersion).$($Json.MinorVersion)" -eq $Association) { return $Property.Value.TrimEnd('\', '/') }
		}
	}
	return $null
}

function Resolve-LcEngine($Ctx) {
	$Association = $null
	try { $Association = (Get-Content -LiteralPath $Ctx.UProject -Raw | ConvertFrom-Json).EngineAssociation } catch { }
	$Root = Get-LcEngineRoot $Association
	$EditorCmd = if ($Root) { Join-Path $Root 'Engine\Binaries\Win64\UnrealEditor-Cmd.exe' } else { $null }
	if (-not $Root -or -not (Test-Path -LiteralPath $EditorCmd -PathType Leaf)) {
		$Tried = if ($Root) { " (tried '$Root')" } else { '' }
		Write-LcError "no engine for association '$Association'$Tried. Set UE_ROOT to an engine root containing"
		[Console]::Error.WriteLine("       Engine\Binaries\Win64\UnrealEditor-Cmd.exe, or register the engine with the launcher.")
		return $false
	}
	$Ctx.UERoot = $Root
	$Ctx.EditorCmd = $EditorCmd
	$Ctx.BuildBat = Join-Path $Root 'Engine\Build\BatchFiles\Build.bat'
	$Ctx.RunUAT = Join-Path $Root 'Engine\Build\BatchFiles\RunUAT.bat'
	return $true
}

# A Python 3.8+ interpreter as @{ Exe; Args }, or $null: python, py -3, then the engine's bundled one.
function Get-LcPython([string] $UERoot) {
	$Candidates = @(@{ Exe = 'python'; Args = @() }, @{ Exe = 'py'; Args = @('-3') })
	if ($UERoot) { $Candidates += @{ Exe = (Join-Path $UERoot 'Engine\Binaries\ThirdParty\Python3\Win64\python.exe'); Args = @() } }
	foreach ($Candidate in $Candidates) {
		if (-not (Get-Command $Candidate.Exe -ErrorAction SilentlyContinue)) { continue }
		# The Microsoft Store alias for python exists on PATH but fails; actually running it is the test.
		$PyArgs = $Candidate.Args
		& $Candidate.Exe @PyArgs -c 'import sys; sys.exit(0 if sys.version_info >= (3, 8) else 1)' 2>$null | Out-Null
		if ($LASTEXITCODE -eq 0) { return [pscustomobject] $Candidate }
	}
	return $null
}

# Editor processes whose command line names this project (or no project at all, which can be any).
function Get-LcRunningEditors($Ctx) {
	$Name = $Ctx.Name + '.uproject'
	$Full = [IO.Path]::GetFullPath($Ctx.UProject).Replace('/', '\')
	@(Get-CimInstance Win32_Process -Filter "Name LIKE 'UnrealEditor%'" -ErrorAction SilentlyContinue |
		Where-Object {
			$Line = "$($_.CommandLine)"
			if ($Line -notmatch '\.uproject') { return $true }
			foreach ($M in [regex]::Matches($Line, '"([^"]+\.uproject)"|(\S+\.uproject)')) {
				$Path = if ($M.Groups[1].Success) { $M.Groups[1].Value } else { $M.Groups[2].Value }
				if ((Split-Path $Path -Leaf) -ne $Name) { continue }
				if (-not [IO.Path]::IsPathRooted($Path)) { return $true }
				if ([IO.Path]::GetFullPath($Path).Replace('/', '\') -eq $Full) { return $true }
			}
			return $false
		})
}

# A running editor holds the module DLLs and the link fails. Report the PIDs and refuse; never kill.
function Assert-LcNoEditor($Ctx) {
	$Running = @(Get-LcRunningEditors $Ctx)
	if ($Running.Count -eq 0) { return $true }
	Write-LcError 'an editor for this project is running and holds the module DLLs; close it first. PIDs:'
	$Running | ForEach-Object { [Console]::Error.WriteLine("       $($_.ProcessId) $($_.Name)") }
	return $false
}

# Quotes one argument as UnrealEditor parses its raw command line (`-Key="Value"` when Value has a space).
function ConvertTo-LcArgument([string] $Arg) {
	if ($Arg -notmatch '[\s"&|<>^()%!]') { return $Arg }
	if ($Arg -match '["%!]') { throw "argument must not contain a double quote, % or !: $Arg" }
	if ($Arg -match '^(-[^=\s]+=)(.*)$') { return $Matches[1] + '"' + $Matches[2].TrimEnd('\') + '"' }
	return '"' + $Arg.TrimEnd('\') + '"'
}

# Runs a program with stdout and stderr merged into $LogPath as raw bytes. cmd.exe owns the redirection, since
# editor children hold the handles past exit. Timeout kills the tree by PID; Status 124.
function Invoke-LcLogged([string] $Exe, [string[]] $Arguments, [string] $LogPath, [int] $TimeoutSeconds = 0) {
	$Deadline = (Get-Date).AddSeconds(30)
	while ($true) {
		try { $Stream = [IO.File]::Open($LogPath, 'OpenOrCreate', 'ReadWrite', 'None'); $Stream.Close(); break }
		catch { if ((Get-Date) -gt $Deadline) { break }; Start-Sleep -Milliseconds 250 }
	}
	$ArgLine = "`"$Exe`" " + ((@($Arguments) | ForEach-Object { ConvertTo-LcArgument $_ }) -join ' ')
	$Process = Start-Process -FilePath $env:ComSpec -ArgumentList "/d /s /c `"$ArgLine >`"$LogPath`" 2>&1`"" -NoNewWindow -PassThru
	# Windows PowerShell only reports ExitCode for a Start-Process object whose handle was opened early.
	$null = $Process.Handle
	if ($TimeoutSeconds -gt 0 -and -not $Process.WaitForExit($TimeoutSeconds * 1000)) {
		& taskkill.exe /PID $Process.Id /T /F 2>&1 | Out-Null
		$null = $Process.WaitForExit(30000)
		return @{ Status = 124; TimedOut = $true }
	}
	$Process.WaitForExit()
	return @{ Status = $Process.ExitCode; TimedOut = $false }
}

function Invoke-LcEditor($Ctx, [string[]] $Arguments, [string] $LogPath, [int] $TimeoutSeconds) {
	return Invoke-LcLogged $Ctx.EditorCmd (@($Ctx.UProject) + $Arguments) $LogPath $TimeoutSeconds
}
