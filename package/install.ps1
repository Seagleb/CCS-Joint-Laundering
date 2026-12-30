# Cash Cleaner Co-op: puts the mod into the game's folder, or takes it out again with -Remove.
#   -Game <folder>  the game's folder, when it is not found by itself
#   -Yes            answer every question with yes
param([string]$Game = "", [switch]$Remove, [switch]$Yes)
$ErrorActionPreference = "Stop"

$AppId = "2488370"
$Exe = "CashCleanerSim-Win64-Shipping"
$Sub = "CashCleanerSimulator\Binaries\Win64"
$New = Join-Path $PSScriptRoot "files"

function Say($text, $color = "Gray") { Write-Host $text -ForegroundColor $color }
function Quit($text) { Say ""; Say $text "Yellow"; exit 1 }
function Ask($text) { if ($Yes) { return $true }; return (Read-Host "$text (y/n)") -match '^\s*[yYjJ]' }
function Has($path) { return Test-Path -LiteralPath $path }
function Hash($path) { return [BitConverter]::ToString([Security.Cryptography.SHA256]::Create().ComputeHash([IO.File]::ReadAllBytes($path))) }
function Same($a, $b) { return (Has $a) -and (Has $b) -and (Hash $a) -eq (Hash $b) }
function IsGame($folder) { return $folder -and (Has "$folder\$Sub\$Exe.exe") }
trap {
    Say ""; Say "That did not work: $($_.Exception.Message)" "Red"
    Say "If access was denied: right-click the .bat file and choose 'Run as administrator'."
    exit 1
}

# ---- where is the game
function FindGame {
    $libs = @()
    foreach ($k in @(@("HKCU:\Software\Valve\Steam", "SteamPath"), @("HKLM:\SOFTWARE\WOW6432Node\Valve\Steam", "InstallPath"), @("HKLM:\SOFTWARE\Valve\Steam", "InstallPath"))) {
        $s = $null; try { $s = (Get-ItemProperty -Path $k[0]).($k[1]) } catch { }
        if (-not $s) { continue }
        $s = $s.Replace("/", "\"); $libs += $s
        if (Has "$s\steamapps\libraryfolders.vdf") { foreach ($m in [regex]::Matches([IO.File]::ReadAllText("$s\steamapps\libraryfolders.vdf"), '"path"\s+"([^"]+)"')) { $libs += $m.Groups[1].Value.Replace("\\", "\") } }
    }
    foreach ($l in ($libs | Select-Object -Unique)) {
        $info = "$l\steamapps\appmanifest_$AppId.acf"; if (-not (Has $info)) { continue }
        $m = [regex]::Match([IO.File]::ReadAllText($info), '"installdir"\s+"([^"]+)"')
        if ($m.Success -and (IsGame "$l\steamapps\common\$($m.Groups[1].Value)")) { return "$l\steamapps\common\$($m.Groups[1].Value)" }
    }
    return ""
}

Say ""
Say "Cash Cleaner Co-op" "Magenta"
if (-not $Remove -and -not (Has "$New\ue4ss\Mods\CashCleanerCoop\native\ccscoop.dll")) { Quit "Some files are missing. Extract the whole zip file first, then start Install.bat from the extracted folder." }
if (-not $Game) { $Game = FindGame }
if (-not (IsGame $Game) -and -not $Yes) {
    Say "The game was not found by itself."
    Say "In Steam: right-click Cash Cleaner Simulator, Manage, Browse local files. Copy the address of that folder."
    $Game = (Read-Host "Paste the folder here").Trim().Trim('"')
}
if (-not (IsGame $Game)) { Quit "Cash Cleaner Simulator was not found. Nothing was changed." }
$Game = (Resolve-Path -LiteralPath $Game).ProviderPath.TrimEnd("\")
Say "Game: $Game"
$running = @(Get-Process -Name $Exe -ErrorAction SilentlyContinue | Where-Object { -not $_.Path -or $_.Path.StartsWith("$Game\", [StringComparison]::OrdinalIgnoreCase) })
if ($running.Count) { Quit "The game is running. Close it and start this again. Nothing was changed." }

$Win = "$Game\$Sub"
$Root = "$Win\ue4ss"                                        # the mod loader UE4SS
$Mod = "$Root\Mods\CashCleanerCoop"
$Note = "$Mod\installed.txt"                                # where the loader came from: "new" (this package), "kept" (it was there), "replaced" (another version was there)
$Old = "$Win\CashCleanerCoop-backup"
$Newer = @("dwmapi.dll", "ue4ss\UE4SS.dll", "ue4ss\UE4SS-settings.ini")
$Older = @("dwmapi.dll", "xinput1_3.dll", "UE4SS.dll", "UE4SS-settings.ini")          # older versions of the loader lie next to the game's program, with their mods in Win64\Mods
$Standard = @("CashCleanerCoop", "shared", "Keybinds", "ActorDumperMod", "BPML_GenericFunctions", "BPModLoaderMod", "CheatManagerEnablerMod", "ConsoleCommandsMod", "ConsoleEnablerMod", "LineTraceMod", "SplitScreenMod", "EventViewerMod", "KismetDebuggerMod", "jsbLuaProfilerMod")

function OtherMods { if (-not (Has "$Root\Mods")) { return @() }; return @(Get-ChildItem -LiteralPath "$Root\Mods" -Directory | Where-Object { $Standard -notcontains $_.Name }) }
function MoveFiles($names, $from, $to) {
    foreach ($n in $names) { if (Has "$from\$n") { New-Item -ItemType Directory -Force -Path (Split-Path "$to\$n") | Out-Null; Move-Item -LiteralPath "$from\$n" -Destination "$to\$n" -Force } }
}
function AddFiles($from, $to) {                             # copies what is missing, replaces nothing
    foreach ($f in @(Get-ChildItem -LiteralPath $from -Recurse -File -Force)) {
        $t = $to + $f.FullName.Substring($from.Length); if (Has $t) { continue }
        New-Item -ItemType Directory -Force -Path (Split-Path $t) | Out-Null; Copy-Item -LiteralPath $f.FullName -Destination $t; Unblock-File -LiteralPath $t
    }
}
$how = ""; if (Has $Note) { $how = [IO.File]::ReadAllText($Note).Trim() }

# ---- take it out
if ($Remove) {
    if (-not (Has $Mod)) { Quit "Cash Cleaner Co-op is not installed there. Nothing was changed." }
    Remove-Item -LiteralPath $Mod -Recurse -Force
    if ($how -eq "replaced" -and (Has "$Old\UE4SS.dll")) {
        foreach ($m in OtherMods) { if (-not (Has "$Win\Mods\$($m.Name)")) { New-Item -ItemType Directory -Force -Path "$Win\Mods" | Out-Null; Move-Item -LiteralPath $m.FullName -Destination "$Win\Mods\$($m.Name)" } }      # added since then
        Remove-Item -LiteralPath "$Win\dwmapi.dll" -Force; Remove-Item -LiteralPath $Root -Recurse -Force
        MoveFiles $Older $Old $Win; Remove-Item -LiteralPath $Old -Recurse -Force; Say "The version of the mod loader UE4SS that was there before is back."
    } elseif ($how -eq "replaced" -and (Has "$Old\ue4ss\UE4SS.dll")) {
        MoveFiles $Newer $Old $Win; Remove-Item -LiteralPath $Old -Recurse -Force; Say "The version of the mod loader UE4SS that was there before is back."
    } elseif ($how -eq "new" -and -not @(OtherMods).Count) {
        if (Has "$Win\dwmapi.dll") { Remove-Item -LiteralPath "$Win\dwmapi.dll" -Force }; Remove-Item -LiteralPath $Root -Recurse -Force
    } else { Say "The mod loader UE4SS stays, for your other mods." }
    Say ""; Say "Cash Cleaner Co-op has been removed. Your saves were not touched." "Green"; exit 0
}

# ---- put it in
$right = (Same "$Win\dwmapi.dll" "$New\dwmapi.dll") -and (Same "$Root\UE4SS.dll" "$New\ue4ss\UE4SS.dll")
$another = (Has "$Root\UE4SS.dll") -or (Has "$Win\UE4SS.dll")
if ($right) { if (-not $how) { $how = "kept" } }
elseif ($another) {
    Say ""; Say "Another version of the mod loader UE4SS is installed there. Cash Cleaner Co-op needs version 4.0.0."
    Say "Your other mods stay, but they were made for the other version. Uninstall.bat brings the old version back."
    if (-not (Ask "Replace it?")) { Quit "Nothing was changed." }
    $how = "replaced"
    if (Has "$Win\UE4SS.dll") {
        MoveFiles $Older $Win $Old
        if (Has "$Win\Mods\mods.txt") { New-Item -ItemType Directory -Force -Path "$Root\Mods" | Out-Null; if (-not (Has "$Root\Mods\mods.txt")) { Copy-Item -LiteralPath "$Win\Mods\mods.txt" -Destination "$Root\Mods\mods.txt" } }
    } else { MoveFiles $Newer $Win $Old }
} elseif (Has "$Win\dwmapi.dll") {
    Quit "There is already a file dwmapi.dll next to the game's program. It belongs to another mod or tool, and Cash Cleaner Co-op needs the same name. Remove that one first if you do not need it: $Win. Nothing was changed."
} else { $how = "new" }

if (Has $Mod) { Remove-Item -LiteralPath $Mod -Recurse -Force }
AddFiles $New $Win
if ($how -eq "replaced" -and (Has "$Old\UE4SS.dll") -and (Has "$Win\Mods")) { AddFiles "$Win\Mods" "$Root\Mods" }
[IO.File]::WriteAllText($Note, $how)
foreach ($n in @("dwmapi.dll", "ue4ss\UE4SS.dll", "ue4ss\Mods\CashCleanerCoop\native\ccscoop.dll", "ue4ss\Mods\CashCleanerCoop\Scripts\main.lua", "ue4ss\Mods\CashCleanerCoop\crew\crew.bin")) { if (-not (Same "$Win\$n" "$New\$n")) { Quit "The file $n did not arrive. An antivirus program may have removed it. Allow it there and start this again." } }

Say ""; Say "Cash Cleaner Co-op is installed." "Green"
Say "Start the game through Steam. There is a CO-OP button in the main menu and in the pause menu."
Say "Your friends need the same version, so give them this same zip file."
exit 0
