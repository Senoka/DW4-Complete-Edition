# The launcher: finds the discs, builds the game from them once, and starts it. "Dynasty Warriors 4 Complete Edition.cmd" opens it.
# Windows PowerShell 5.1 and WPF, both part of Windows, so there is nothing to install. The window is window.xaml; everything to be seen in it is
# Dynasty Warriors 4's own and comes from the player's disc (art.cs). Before there is a disc the window is plain.
#
#   <image or folder>...  looks there for the discs (what is dropped onto the .cmd file arrives like this)
#   -Pictures <folder>     for tests: saves a picture of every page and ends; no window opens
# PS2_WINDOW_BACK=1 (tests): the window opens behind the others and does not take the keyboard.
[CmdletBinding(PositionalBinding = $false)]  # so that a dropped folder is never taken for -Pictures
param([string]$Pictures = '', [Parameter(ValueFromRemainingArguments = $true)][string[]]$Look = @())

$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName PresentationFramework, PresentationCore, WindowsBase, System.Windows.Forms, System.Xaml
if (-not ('Dw4.Discs' -as [type])) { Add-Type -TypeDefinition ([IO.File]::ReadAllText((Join-Path $PSScriptRoot 'discs.cs'))) }
if (-not ('Dw4.Art' -as [type])) { Add-Type -TypeDefinition ([IO.File]::ReadAllText((Join-Path $PSScriptRoot 'art.cs'))) -ReferencedAssemblies PresentationFramework, PresentationCore, WindowsBase, System.Xaml }

$Native = Split-Path -Parent $PSScriptRoot
$Root = Split-Path -Parent $Native
$Engine = Join-Path $Native 'ps2-native-recomp'
$Game = Join-Path $Engine 'build\native-dw4ce\DW4CompleteEdition.exe'
$Before = Join-Path $Engine 'build\native-dw4ce\ps2run.exe'  # its name up to 1.17: there until the update is built
$Core = Join-Path $Engine 'games\dw4ce\core.elf'
$DiscFile = Join-Path $Native 'discs.txt'
$Saves = Join-Path $(if ($env:RECOMPLAUNCHER_DATA) { $env:RECOMPLAUNCHER_DATA } else { $Native }) 'saves'  # RecompLauncher keeps them in a folder of its own
$OwnFile = Join-Path $Saves 'launcher.txt'
$LogFile = Join-Path $Native 'setup.log'
$PlayFile = Join-Path $Root 'Play DW4 Complete Edition.cmd'
[Dw4.Discs]::Python = Join-Path $Engine 'tools\portable\python\python.exe'; [Dw4.Discs]::Script = Join-Path $Native 'discs.py'  # they look into .chd files
$Titles = @{ XL = 'Xtreme Legends'; EMPIRES = 'Empires'; DW2 = 'Dynasty Warriors 2'; SW1 = 'Samurai Warriors: Xtreme Legends' }
$Utf8 = New-Object Text.UTF8Encoding $false

$reader = [Xml.XmlReader]::Create((Join-Path $PSScriptRoot 'window.xaml'))
$Window = [Windows.Markup.XamlReader]::Load($reader)
$reader.Close()
$Ui = @{}
foreach ($m in [regex]::Matches([IO.File]::ReadAllText((Join-Path $PSScriptRoot 'window.xaml')), 'x:Name="(\w+)"')) {
    $found = $Window.FindName($m.Groups[1].Value)
    if ($found) { $Ui[$m.Groups[1].Value] = $found }
}
$State = @{ Discs = @{}; Search = $null; Build = $null; Group = $null; Play = $null; Page = ''; Rows = @{}; Started = $null; NinjaFrom = $null; LogOpen = $false; Bar = 0.0; Art = $null; ArtTask = $null; ArtFrom = ''; Words = @{}; Said = @{}; Frame = 0 }

function Brush([string]$name) { $Window.FindResource($name) }

# ---- the lettering of the game's menu; without the disc the same in plain words
function Get-WordPicture([string]$text, [double]$size, [bool]$chosen) {
    $key = "$text|$chosen"
    if (-not $State.Words[$key]) { $State.Words[$key] = if ($chosen) { $State.Art.Word($text, 1.15, 1.02, 0.3) } else { $State.Art.Word($text, 1, 1, 1) } }
    $p = $State.Words[$key]
    New-Object Windows.Controls.Image -Property @{ Source = $p; Width = $p.PixelWidth * $size; Height = $p.PixelHeight * $size; Stretch = 'Fill' }
}
function Set-Word([string]$name, [string]$text, [double]$size = 0.9) {
    $State.Said[$name] = @($text, $size)
    [Windows.Automation.AutomationProperties]::SetName($Ui[$name], $text)
    $Ui[$name].Content = if ($State.Art) { Get-WordPicture $text $size $false } else { $text }
}
function Set-Switch([string]$name, [string]$text) {  # as in the game's options: both choices, the one that holds in yellow
    [Windows.Automation.AutomationProperties]::SetName($Ui[$name], $text)
    $on = [bool]$Ui[$name].IsChecked
    if (-not $State.Art) { $Ui[$name].Content = $text + $(if ($on) { ': ON' } else { ': OFF' }); return }
    $row = New-Object Windows.Controls.StackPanel -Property @{ Orientation = 'Horizontal' }
    [void]$row.Children.Add((Get-WordPicture $text 0.6 $false))
    foreach ($k in @('ON', $on), @('OFF', (-not $on))) { $p = Get-WordPicture $k[0] 0.6 $k[1]; $p.Margin = '10,0,0,0'; $p.Opacity = if ($k[1]) { 1 } else { 0.5 }; [void]$row.Children.Add($p) }
    $Ui[$name].Content = $row
}
function Get-Mark([string]$which) {  # done, now, waiting, wrong: the stars of an army's morale and the red cross
    if (-not $State.Art) { return @{ done = '+'; now = '>'; waiting = '-'; wrong = 'x' }[$which] }
    $size = if ($which -eq 'wrong') { 26 } else { 24 }
    $p = New-Object Windows.Controls.Image -Property @{ Source = $(if ($which -eq 'wrong') { $State.Art.Cross } elseif ($which -eq 'waiting') { $State.Art.NoStar } else { $State.Art.Star }); Width = $size; Height = $size }
    if ($which -eq 'now' -and [Windows.SystemParameters]::ClientAreaAnimation) {
        $a = New-Object Windows.Media.Animation.DoubleAnimation 1, 0.25, ([TimeSpan]::FromSeconds(0.7)); $a.AutoReverse = $true; $a.RepeatBehavior = 'Forever'
        $p.BeginAnimation([Windows.UIElement]::OpacityProperty, $a)
    }
    $p
}

# ---- the pictures of the disc
function Start-Art {
    $iso = $State.Discs.XL
    if ($State.Art -or $State.ArtTask -or -not $iso -or $iso -eq $State.ArtFrom -or $iso -notlike '*.iso' -or -not (Test-Path -LiteralPath $iso)) { return }
    $State.ArtFrom = $iso
    $State.ArtTask = [Dw4.Art]::LoadLater($iso, (Join-Path $Saves 'launcher'))
}
function Complete-Art {
    $t = $State.ArtTask; $State.ArtTask = $null
    if ($t.IsFaulted) { throw $t.Exception.GetBaseException() }  # stays plain; the reason goes into launcher-problem.log
    $a = $State.Art = $t.Result
    foreach ($k in 'Map', 'Spear', 'Blade', 'Logo', 'BarLeft', 'BarMiddle', 'BarRight') { $Ui[$k].Source = $a.$k }
    $Ui.BandRod.Source = $Ui.ScrollTop.Source = $a.RodTop; $Ui.ScrollBottom.Source = $a.RodBottom
    $Ui.ScrollPaper.Fill = $Ui.BandPaper.Fill = New-Object Windows.Media.ImageBrush $a.Paper
    $Ui.Bar.Fill = New-Object Windows.Media.ImageBrush $a.BarFill
    $Window.Icon = $a.Icon
    if ($a.FontFolder) { $State.Font = New-Object Windows.Media.FontFamily (New-Object Uri ('file:///' + $a.FontFolder.Replace('\', '/').TrimEnd('/') + '/')), './#DW4, Segoe UI'; $Window.FontFamily = $State.Font }
    $State.Flames = New-Object Windows.Media.Imaging.WriteableBitmap $a.FireWide, $a.FireHigh, 96, 96, ([Windows.Media.PixelFormats]::Bgr32), $null
    $Ui.Fire.Source = $State.Flames
    Step-Fire
    foreach ($k in @($State.Said.Keys)) { Set-Word $k $State.Said[$k][0] $State.Said[$k][1] }
    Show-Screen
    foreach ($k in @($State.Rows.Keys)) { $State.Rows[$k].Mark.Content = Get-Mark $State.Rows[$k].State }
    if ($State.Page -eq 'Setup') { Update-Setup }
    if ($State.Page) { Show-Back $State.Page }
}
function Step-Fire {
    if (-not $State.Art -or $Ui.Fire.Visibility -ne 'Visible') { return }
    $a = $State.Art; $State.Frame = ($State.Frame + 1) % $a.Fire.Count
    $State.Flames.WritePixels((New-Object Windows.Int32Rect 0, 0, $a.FireWide, $a.FireHigh), $a.Fire[$State.Frame], $a.FireWide * 4, 0)
}
function Show-Back([string]$name) {
    $Ui.Fire.Visibility = if ($State.Art -and $name -eq 'Home') { 'Visible' } else { 'Collapsed' }
    $Ui.Map.Visibility = if ($State.Art -and $name -ne 'Home') { 'Visible' } else { 'Collapsed' }
    $Ui.Scroll.Visibility = if ($name -ne 'Home') { 'Visible' } else { 'Collapsed' }
}

# ---- what is there
function Test-Built { ((Test-Path -LiteralPath $Game) -or (Test-Path -LiteralPath $Before)) -and (Test-Path -LiteralPath $Core) }
function Test-Disc([string]$key) { $State.Discs[$key] -and (Test-Path -LiteralPath $State.Discs[$key]) }
function Test-Discs { Test-Disc 'XL' }  # Dynasty Warriors 4 itself is not needed: all of it is on this disc too
function Test-EmpiresBuilt { Test-Path -LiteralPath (Join-Path $Engine 'games\dw4ce\menu_emp.bin') }  # port.sh makes it only with the disc of Empires
function Test-Dw2Built { Test-Path -LiteralPath (Join-Path $Engine 'games\dw4ce\dw2.bin') }  # DW2 MODE: made only with the disc of Dynasty Warriors 2
function Test-Sw1Built { Test-Path -LiteralPath (Join-Path $Engine 'games\dw4ce\sw1.made') }  # the characters of Samurai Warriors likewise
function Test-Ready { Test-Path -LiteralPath (Join-Path $Engine 'ready\made.txt') }  # the download, with everything in it; else the source code alone
function Test-Update {  # a newer download was unpacked over the old one
    if (-not (Test-Ready) -or -not (Test-Built)) { return $false }
    $now = Join-Path $Engine 'ready\made.txt'; $then = Join-Path (Split-Path -Parent $Game) 'made.txt'
    -not (Test-Path -LiteralPath $then) -or [IO.File]::ReadAllText($now) -ne [IO.File]::ReadAllText($then)
}

function Read-Discs {
    $State.Discs = @{}
    if (Test-Path -LiteralPath $DiscFile) {
        foreach ($line in [IO.File]::ReadAllLines($DiscFile)) { $k, $v = $line -split '=', 2; if ($Titles[$k] -and $v) { $State.Discs[$k] = $v } }
    }
}

function Save-Discs {
    $lines = foreach ($k in 'XL', 'EMPIRES', 'DW2', 'SW1') { if ($State.Discs[$k]) { "$k=" + $State.Discs[$k].Replace('\', '/') } }
    [IO.File]::WriteAllText($DiscFile, (@($lines) -join "`n") + "`n", $Utf8)
}

# ---- the pages
function Show-Page([string]$name) {
    $State.Page = $name
    foreach ($p in 'Home', 'Setup', 'Work') { $Ui[$p].Visibility = if ($p -eq $name) { 'Visible' } else { 'Collapsed' } }
    Show-Back $name
    if ($name -eq 'Home') { $Ui.Play.Focus() | Out-Null }
    if ($name -eq 'Setup') { Update-Setup }
}

function Show-HomeNote([string]$text) {
    if (-not $text -and (Test-Update)) { $text = 'A newer version is here. Choose DISCS, then UPDATE.' }
    if (-not $text -and -not (Test-EmpiresBuilt)) { $text = 'Empires is not part of this build. Add its disc under DISCS whenever you like.' }
    $Ui.HomeNote.Text = $text
}

function Update-Setup {
    foreach ($k in 'XL', 'EMPIRES', 'DW2', 'SW1') {
        $there = Test-Disc $k
        $Ui["Disc$k"].Text = if ($there) { $State.Discs[$k].Replace('/', '\') } elseif ($State.Search) { 'Looking...' } elseif ($State.Discs[$k]) { 'No longer at ' + $State.Discs[$k].Replace('/', '\') } `
            elseif ($k -eq 'EMPIRES') { 'Optional. Without it there is no Empire Mode, and OFFICER EDIT is the old one' } elseif ($k -eq 'DW2') { 'Optional. Adds DW2 Mode, the eight battlefields of Dynasty Warriors 2' } elseif ($k -eq 'SW1') { 'Optional. Adds its 19 characters as playable officers' } else { 'Still needed (USA version)' }
        $Ui["Disc$k"].ToolTip = $Ui["Disc$k"].Text
        $Ui["Disc$k"].Foreground = Brush 'Quiet'
        $Ui["Mark$k"].Content = Get-Mark $(if ($there) { 'done' } else { 'waiting' })
    }
    $built = Test-Built
    $Ui.Install.IsEnabled = (Test-Discs) -and -not $State.Search
    Set-Word 'Install' $(if (-not $built) { 'SET UP' } elseif (Test-Update) { 'UPDATE' } elseif ((Test-Disc 'EMPIRES') -and -not (Test-EmpiresBuilt)) { 'ADD EMPIRES' } elseif (((Test-Disc 'DW2') -and -not (Test-Dw2Built)) -or ((Test-Disc 'SW1') -and -not (Test-Sw1Built))) { 'ADD DISC' } else { 'SET UP AGAIN' }) 1.15
    $Ui.SetupBack.Visibility = if ($built -and (Test-Discs)) { 'Visible' } else { 'Collapsed' }
    $Ui.SetupCost.Text = if (Test-Update) { 'This is a newer version than the game that is built. Your saves stay as they are.' }
        elseif ($built) { 'The game is built. Building it again is only needed after an update, or to add a game. Your saves stay as they are.' }
        else { 'Your PC makes the game from your discs. That takes about 1 to 10 minutes and is needed only once.' }
}

# ---- finding the discs
function Start-Search([string[]]$places) {
    if ($State.Search -or $State.Build) { return }
    $Ui.SetupNote.Text = ''
    $State.Search = [Dw4.Discs]::FindLater($places)
    Update-Setup
}

function Complete-Search {
    $answers = @(if ($State.Search.IsFaulted) { } else { $State.Search.Result })
    $State.Search = $null
    $wrong = @(); $good = 0; $taken = @{}
    foreach ($a in $answers) {
        if ($a.Key) { $good++; if (-not $taken[$a.Key]) { $taken[$a.Key] = 1; $State.Discs[$a.Key] = $a.Path } }
    }
    foreach ($a in $answers) {
        if (-not $a.Key -and -not ($good -and -not $a.Named -and $a.Text -like '*is not needed*') -and ($a.Named -or $a.Text -like 'Dynasty Warriors 4*' -or $a.Text -like 'packed*' -or $a.Text -like 'Samurai Warriors*' -or (Split-Path -Leaf $a.Path) -match 'dynasty.*(4|iv\b)')) { $wrong += (Split-Path -Leaf $a.Path) + ': ' + $a.Text + '.' }
    }
    if ($good) { Save-Discs }
    $Ui.SetupNote.Text = if ($wrong.Count) { @($wrong | Select-Object -First 2) -join "`n" } elseif (-not $good) { 'None of the games is in there. They have to be .iso or .chd files; Dynasty Warriors 2 can be a .cue with its .bin.' } else { '' }
    Update-Setup
}

# ---- building
function Add-Row([string]$key, [string]$text) {
    $line = New-Object Windows.Controls.StackPanel -Property @{ Orientation = 'Horizontal'; Margin = '0,0,0,9' }
    $mark = New-Object Windows.Controls.ContentControl -Property @{ Width = 38; Height = 26; VerticalAlignment = 'Center'; Focusable = $false }
    $word = New-Object Windows.Controls.TextBlock -Property @{ Text = $text; FontSize = 19; VerticalAlignment = 'Center' }
    [void]$line.Children.Add($mark); [void]$line.Children.Add($word); [void]$Ui.Steps.Children.Add($line)
    $State.Rows[$key] = @{ Mark = $mark; Word = $word; State = '' }
    Set-Row $key 'waiting'
}

function Set-Row([string]$key, [string]$to) {
    $row = $State.Rows[$key]
    if (-not $row -or $row.State -eq $to) { return }
    $row.State = $to
    $row.Mark.Content = Get-Mark $to
    $row.Word.Opacity = if ($to -eq 'waiting') { 0.55 } else { 1 }
}

# The steps with the share of the time each takes (measured: nearly all of it is the last one).
$Steps = @(
    @{ Key = 'discs'; Text = 'Reading your discs'; Share = 2 },
    @{ Key = 'emp'; Text = 'Translating Empires'; Share = 5 }, @{ Key = 'ce'; Text = 'Translating Dynasty Warriors 4 and Xtreme Legends'; Share = 8 }, @{ Key = 'build'; Text = 'Building the game'; Share = 85 })

function Show-Work {
    $Ui.Steps.Children.Clear(); $State.Rows = @{}
    foreach ($s in $Steps) {
        if ($s.Key -eq 'emp' -and -not (Test-Disc 'EMPIRES')) { continue }
        Add-Row $s.Key $s.Text
    }
    Set-Word 'WorkHead' 'SETTING UP' 1.1
    $Ui.WorkText.Text = 'This is needed only once. You can use the PC meanwhile.'
    $Ui.WorkDetail.Text = $Ui.WorkTime.Text = ''
    $Ui.Retry.Visibility = $Ui.OpenLogs.Visibility = 'Collapsed'
    $Ui.Stop.Visibility = 'Visible'; Set-Word 'Stop' 'STOP' 0.72
    $State.Bar = 0.0; $Ui.Bar.Width = 0
    Show-Page 'Work'
}

function Start-Build {
    if ($State.Build -or -not (Test-Discs)) { return }
    if (Get-Running) { $Ui.SetupNote.Text = 'The game is running. Close it first.'; return }
    Show-Work
    $State.Started = Get-Date; $State.NinjaFrom = $null
    $State.Build = Start-Process powershell.exe -PassThru -WindowStyle Hidden -WorkingDirectory $Root -RedirectStandardOutput $LogFile -RedirectStandardError ($LogFile + '.err') `
        -ArgumentList '-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', ('"{0}"' -f (Join-Path $PSScriptRoot 'build.ps1'))
    $State.Group = New-Object Dw4.Group $State.Build.Handle  # (asking for the handle also keeps the exit code)
    [Dw4.Awake]::Set($true)
}

function Read-Tail([string]$file, [int]$bytes) {
    try {
        $s = [IO.File]::Open($file, 'Open', 'Read', 'ReadWrite, Delete')
        try { [void]$s.Seek([Math]::Max(0, $s.Length - $bytes), 'Begin'); (New-Object IO.StreamReader $s, $Utf8).ReadToEnd() } finally { $s.Dispose() }
    } catch { '' }
}

function Set-Bar([double]$to) {
    if ($to -gt $State.Bar) { $State.Bar = $to }
    $Ui.Bar.Width = [Math]::Max(6.0, $Ui.Bar.Parent.ActualWidth * [Math]::Min(1.0, $State.Bar))
}

function Get-TimeLeft([int]$have, [int]$all) {
    if (-not $State.NinjaFrom) { $State.NinjaFrom = @{ Time = Get-Date; Have = $have } }
    $done = $have - $State.NinjaFrom.Have; $took = ((Get-Date) - $State.NinjaFrom.Time).TotalSeconds
    if ($done -ge 15 -and $took -gt 15) { 'about {0} min left' -f [Math]::Max(1, [Math]::Ceiling($took / $done * ($all - $have) / 60)) }
}

function Step-Build {
    $text = Read-Tail $LogFile 30000
    $at = 'discs'; $inside = 0.0; $detail = ''; $left = ''
    if ($text -match '(?m)^== 2 of 4') { $at = if ($State.Rows.emp) { 'emp' } else { 'discs' } }
    if ($text -match '(?m)^== 3 of 4') { $at = 'ce' }
    if ($text -match '(?m)^== building') { $at = 'build' }
    if (Test-Ready) {  # setup.py says itself how far it is
        $n = [regex]::Matches($text.Substring($text.LastIndexOf('== ') + 1), '(?m)^@part (\d+) (\d+)')
        if ($n.Count) {
            $have = [int]$n[$n.Count - 1].Groups[1].Value; $all = [Math]::Max(1, [int]$n[$n.Count - 1].Groups[2].Value)
            $inside = $have / $all
            if ($at -eq 'build') { $detail = "$have of $all parts"; $left = Get-TimeLeft $have $all }
        }
    } elseif ($at -in 'emp', 'ce') {
        $log = Read-Tail (Join-Path $Native "port-$at.log") 60000
        $n = [regex]::Matches($log, '(?m)^== \[(\d)/6\]')
        if ($n.Count) { $inside = ([int]$n[$n.Count - 1].Groups[1].Value - 1) / 5.0 }
        if ($at -eq 'ce' -and $inside -ge 1) {  # first the engine (a fifth of the time), then the game
            $at = 'build'; $inside = 0.0
            $logs = @(Get-ChildItem (Join-Path $Engine 'build') -Filter ninja.log -Recurse -Depth 1 -ErrorAction SilentlyContinue | Where-Object { $_.LastWriteTime -gt $State.Started -and $_.Directory.Name -like '*native-*' } | Sort-Object LastWriteTime)
            if ($logs.Count) {
                $last = $logs[-1].Directory.Name -eq 'native-dw4ce'
                $n = [regex]::Matches((Read-Tail $logs[-1].FullName 4000), '\[(\d+)/(\d+)\]')
                if ($n.Count) {
                    $have = [int]$n[$n.Count - 1].Groups[1].Value; $all = [int]$n[$n.Count - 1].Groups[2].Value
                    $inside = if ($last) { 0.2 + 0.8 * $have / $all } else { 0.2 * $have / $all }
                    $detail = if ($last) { "$have of $all parts of the game" } else { "$have of $all parts of the engine" }
                    if ($last) { $left = Get-TimeLeft $have $all }
                }
            }
        }
    }
    $sum = 0.0; $before = 0.0; $passed = $false
    foreach ($s in $Steps) {
        if (-not $State.Rows[$s.Key]) { continue }
        $sum += $s.Share
        if ($s.Key -eq $at) { $passed = $true; $before += $s.Share * [Math]::Min(1.0, $inside); Set-Row $s.Key 'now' }
        elseif (-not $passed) { $before += $s.Share; Set-Row $s.Key 'done' }
    }
    Set-Bar ($before / $sum)
    $Ui.WorkDetail.Text = $detail
    $Ui.WorkTime.Text = if ($left) { $left } else { '{0:m\:ss}' -f ((Get-Date) - $State.Started) }
    if ($State.LogOpen) { Update-Log }
    if (-not $State.Build.HasExited) { return }

    $code = $State.Build.ExitCode; $State.Group.Dispose(); $State.Build = $State.Group = $null
    [Dw4.Awake]::Set($false)
    if ($code -eq 0 -and (Test-Built)) {
        foreach ($k in @($State.Rows.Keys)) { Set-Row $k 'done' }
        Read-Discs; Start-Art
        Show-Page 'Home'; Show-HomeNote 'The game is ready. Have fun!'
        return
    }
    Set-Row $at 'wrong'
    $lines = @((Read-Tail $LogFile 6000) -split "`r?`n" | Where-Object { $_.Trim() -and $_ -notmatch '^(==|@part)' })
    Set-Word 'WorkHead' 'SETUP FAILED' 1.1
    $Ui.WorkText.Text = if ($lines.Count) { $lines[$lines.Count - 1].Trim() } else { 'The build stopped without a message. DETAILS has what is known.' }
    $Ui.WorkDetail.Text = 'What is done already is kept. TRY AGAIN goes on from there.'; $Ui.WorkTime.Text = ''
    $Ui.Retry.Visibility = $Ui.OpenLogs.Visibility = 'Visible'; Set-Word 'Stop' 'RETURN' 0.72
}

function Update-Log {
    $text = (Read-Tail $LogFile 5000) -replace '(?m)^@part.*\r?\n', ''
    $which = if (Test-Ready) { } elseif ($text -match '(?m)^== 3 of 4') { 'ce' } elseif ($text -match '(?m)^== 2 of 4') { 'emp' }
    if ($which) { $text += "`n" + (Read-Tail (Join-Path $Native "port-$which.log") 1500) }
    if ($which -and $State.NinjaFrom) { $text += "`n" + (Read-Tail (Join-Path $Engine 'build\native-dw4ce\ninja.log') 1200) }
    $text += Read-Tail ($LogFile + '.err') 1500
    if ($Ui.LogText.Text -ne $text) { $Ui.LogText.Text = $text; $Ui.LogText.ScrollToEnd() }
}

function Stop-Build {
    if ($State.Build) {
        $State.Group.End(); $State.Group.Dispose()
        $State.Build = $State.Group = $null
        [Dw4.Awake]::Set($false)
    }
    if ((Test-Built) -and (Test-Discs)) { Show-Page 'Home'; Show-HomeNote '' } else { Show-Page 'Setup' }
}

# ---- playing
function Get-Running {
    foreach ($p in @(Get-Process DW4CompleteEdition, ps2run -ErrorAction SilentlyContinue)) { try { if ($p.Path -eq $Game -or $p.Path -eq $Before) { return $p } } catch { } }
}

function Start-Game {
    if ($State.Play) { return }
    if (Get-Running) { Show-HomeNote 'The game is already running.'; return }
    Read-Discs
    if (-not (Test-Built) -or -not (Test-Path -LiteralPath $Game) -or -not (Test-Discs)) { Show-Page 'Setup'; return }
    $full = if ($Ui.Full.IsChecked) { ' --fullscreen' } else { '' }
    # the same start as without the launcher; "< nul" so that it never waits for a key in a window nobody sees
    $psi = New-Object Diagnostics.ProcessStartInfo 'cmd.exe', ('/d /c ""{0}"{1} < nul"' -f $PlayFile, $full)
    $psi.UseShellExecute = $false; $psi.CreateNoWindow = $true; $psi.WorkingDirectory = $Root
    [void][Diagnostics.Process]::Start($psi)
    $State.Play = @{ Since = Get-Date; Process = $null }
    $Ui.Play.IsEnabled = $false
    Show-HomeNote 'Starting...'
}

function Step-Play {
    $p = $State.Play
    if (-not $p.Process) { $p.Process = Get-Running }
    $waited = ((Get-Date) - $p.Since).TotalSeconds
    if ($p.Process) {
        $p.Process.Refresh()
        if (-not $p.Process.HasExited -and ($p.Process.MainWindowHandle -ne [IntPtr]::Zero) -and $waited -gt 2) { $Window.Close(); return }
    }
    if (($p.Process -and $p.Process.HasExited) -or $waited -gt 40) {
        $State.Play = $null; $Ui.Play.IsEnabled = $true
        Show-HomeNote 'The game did not start. Its graphics need a card with Direct3D 12 or Vulkan and an up-to-date driver.'
    }
}

function New-Shortcut([string]$folder) {
    $link = (New-Object -ComObject WScript.Shell).CreateShortcut((Join-Path $folder 'Dynasty Warriors 4 Complete Edition.lnk'))
    $link.TargetPath = Join-Path $env:SystemRoot 'System32\WindowsPowerShell\v1.0\powershell.exe'
    $link.Arguments = '-NoProfile -ExecutionPolicy Bypass -WindowStyle Hidden -File "{0}"' -f (Join-Path $PSScriptRoot 'launcher.ps1')
    $link.WorkingDirectory = $Root; $link.WindowStyle = 7
    $icon = Join-Path $Saves 'launcher\dw4.ico'; if (Test-Path -LiteralPath $icon) { $link.IconLocation = "$icon,0" }
    $link.Save()
}

# ---- putting it together
foreach ($w in @('Edition', 'COMPLETE EDITION', 0.55), @('Play', 'PLAY', 1.9), @('ToDiscs', 'DISCS', 1.1), @('ToSaves', 'SAVES', 1.1), @('ToShortcut', 'SHORTCUT', 1.1), @('SetupHead', 'DISCS', 1.1), @('PickFolder', 'OPEN FOLDER', 0.75), @('PickFiles', 'OPEN FILES', 0.75),
    @('SetupBack', 'RETURN', 0.9), @('Retry', 'TRY AGAIN', 0.72), @('ShowLog', 'DETAILS', 0.72), @('OpenLogs', 'LOG', 0.72)) { Set-Word @w }
# on a small screen everything becomes smaller together
$fit = [Math]::Min(1.0, [Math]::Min([Windows.SystemParameters]::WorkArea.Width / 1130, [Windows.SystemParameters]::WorkArea.Height / 670))
if ($fit -lt 1 -and -not $Pictures) { $Window.Width *= $fit; $Window.Height *= $fit; $Window.Content.LayoutTransform = New-Object Windows.Media.ScaleTransform $fit, $fit }
if (Test-Path -LiteralPath $OwnFile) { $Ui.Full.IsChecked = [IO.File]::ReadAllText($OwnFile) -match 'fullscreen = on' }
# the game has the same switch in its GRAPHICS page and writes it down when it is left: that one is newer
$SetFile = Join-Path $Saves 'graphics.ini'
if (Test-Path -LiteralPath $SetFile) { $m = [regex]::Match([IO.File]::ReadAllText($SetFile), '(?m)^full_screen = (\d)'); if ($m.Success) { $Ui.Full.IsChecked = $m.Groups[1].Value -ne '0'; $Ui.Exclusive.IsChecked = $m.Groups[1].Value -eq '2' } }
function Get-Setting([string]$name) { if (Test-Path -LiteralPath $SetFile) { $m = [regex]::Match([IO.File]::ReadAllText($SetFile), "(?m)^$name = (\d+)"); if ($m.Success) { return [int]$m.Groups[1].Value } }; return 0 }
function Set-Setting([string]$name, [int]$value) {
    if (-not (Test-Path -LiteralPath $SetFile)) {  # before the first start: the game takes its own values for whatever is not in it
        if ($name -ne 'locked_characters') { return }
        [void][IO.Directory]::CreateDirectory($Saves); [IO.File]::WriteAllText($SetFile, '')
    }
    $t = [IO.File]::ReadAllText($SetFile); $line = "$name = $value"
    $t = if ([regex]::IsMatch($t, "(?m)^$name = \d+")) { [regex]::Replace($t, "(?m)^$name = \d+", $line) } else { ($t.TrimEnd() + "`n$line`n").TrimStart() }
    [IO.File]::WriteAllText($SetFile, $t)
}
$Ui.Earn.IsChecked = (Get-Setting 'locked_characters') -ne 0
function Show-Screen {  # exclusive full screen can be chosen once the game has written its settings; before that it is in the game's own GRAPHICS page
    $can = $Ui.Full.IsChecked -and (Test-Path -LiteralPath $SetFile)
    $Ui.Exclusive.Visibility = if ($can) { 'Visible' } else { 'Collapsed' }
    $Ui.Mode.Visibility = if ($can -and $Ui.Exclusive.IsChecked) { 'Visible' } else { 'Collapsed' }
    Set-Switch 'Full' 'FULL SCREEN'; Set-Switch 'Exclusive' 'EXCLUSIVE'; Set-Switch 'Earn' 'EARN CHARACTERS'
    $w = Get-Setting 'exclusive_width'; $h = Get-Setting 'exclusive_height'; $hz = Get-Setting 'exclusive_hertz'
    $Ui.Mode.Content = if ($w -and $h) { "$w x $h" + $(if ($hz) { ", $hz Hz" } else { '' }) } else { 'Automatic' }
}
Show-Screen
Read-Discs
Start-Art

if ($Pictures) {  # every page as it would look, drawn without a window on the screen
    if ($State.ArtTask) { [void]$State.ArtTask.Wait(20000); Complete-Art }
    $content = $Window.Content; $Window.Content = $null
    [Windows.Documents.TextElement]::SetForeground($content, $Window.Foreground); [Windows.Documents.TextElement]::SetFontFamily($content, $Window.FontFamily); [Windows.Documents.TextElement]::SetFontSize($content, 14)
    $shot = { param($name)
        $size = New-Object Windows.Size 1120, 660
        foreach ($n in 1, 2) { $content.Measure($size); $content.Arrange((New-Object Windows.Rect $size)); $content.UpdateLayout(); if ($State.Page -eq 'Work') { Set-Bar $State.Bar } }
        $map = New-Object Windows.Media.Imaging.RenderTargetBitmap 1680, 990, 144, 144, ([Windows.Media.PixelFormats]::Pbgra32)
        $map.Render($content)
        $png = New-Object Windows.Media.Imaging.PngBitmapEncoder; $png.Frames.Add([Windows.Media.Imaging.BitmapFrame]::Create($map))
        $out = [IO.File]::Create((Join-Path $Pictures "$name.png")); $png.Save($out); $out.Dispose() }
    $State.Discs = @{ XL = "$DiscFile" }  # any file that is there; the picture shows made-up places
    Show-Page 'Home'; $Ui.HomeNote.Text = ''; & $shot 'home'
    Show-Page 'Setup'; $Ui.DiscXL.Text = 'D:\Discs\Xtreme Legends.iso'; Set-Word 'Install' 'SET UP' 1.15; $Ui.SetupBack.Visibility = 'Collapsed'
    $Ui.SetupCost.Text = 'Your PC makes the game from your discs. That takes about 1 to 10 minutes and is needed only once.'
    & $shot 'discs'
    $State.Discs.EMPIRES = "$DiscFile"; Show-Work; foreach ($k in 'discs', 'emp', 'ce') { Set-Row $k 'done' }; Set-Row 'build' 'now'
    $State.Bar = 0.62; $Ui.WorkDetail.Text = '264 of 425 parts'; $Ui.WorkTime.Text = 'about 3 min left'; & $shot 'building'
    Set-Row 'build' 'wrong'; Set-Word 'WorkHead' 'SETUP FAILED' 1.1; $Ui.WorkText.Text = 'This step did not work. The whole log is in native/port-ce.log'; $Ui.Retry.Visibility = $Ui.OpenLogs.Visibility = 'Visible'; Set-Word 'Stop' 'RETURN' 0.72
    & $shot 'problem'
    exit 0
}

$Ui.Grip.Add_MouseLeftButtonDown({ $Window.DragMove() })
$Ui.Close.Add_Click({ $Window.Close() })
$Ui.Small.Add_Click({ $Window.WindowState = 'Minimized' })
$Ui.Play.Add_Click({ Start-Game })
$earn = { Set-Setting 'locked_characters' $(if ($Ui.Earn.IsChecked) { 1 } else { 0 }); Show-Screen }; $Ui.Earn.Add_Checked($earn); $Ui.Earn.Add_Unchecked($earn)
$keep = { [void][IO.Directory]::CreateDirectory($Saves); [IO.File]::WriteAllText($OwnFile, 'fullscreen = ' + $(if ($Ui.Full.IsChecked) { 'on' } else { 'off' }) + "`r`n")
    Set-Setting 'full_screen' $(if (-not $Ui.Full.IsChecked) { 0 } elseif ($Ui.Exclusive.IsChecked) { 2 } else { 1 })
    Show-Screen }
$Ui.Full.Add_Checked($keep); $Ui.Full.Add_Unchecked($keep); $Ui.Exclusive.Add_Checked($keep); $Ui.Exclusive.Add_Unchecked($keep)
$Ui.Mode.Add_Click({
    $menu = New-Object Windows.Controls.ContextMenu; $menu.PlacementTarget = $Ui.Mode; $menu.Placement = 'Bottom'; $menu.MaxHeight = 420; $menu.FontSize = 16; if ($State.Font) { $menu.FontFamily = $State.Font }
    foreach ($m in @(, @(0, 0, 0)) + @([Dw4.Screen]::Modes() | ForEach-Object { , $_ })) {
        $item = New-Object Windows.Controls.MenuItem; $item.Tag = $m
        $item.Header = if ($m[0]) { '{0} x {1}, {2} Hz' -f $m[0], $m[1], $m[2] } else { 'Automatic (your resolution, best refresh rate for 60 fps)' }
        $item.Add_Click({ param($from) $c = $from.Tag; Set-Setting 'exclusive_width' $c[0]; Set-Setting 'exclusive_height' $c[1]; Set-Setting 'exclusive_hertz' $c[2]; Show-Screen })
        [void]$menu.Items.Add($item)
    }
    $menu.IsOpen = $true })
$Ui.ToDiscs.Add_Click({ $Ui.SetupNote.Text = ''; Read-Discs; Show-Page 'Setup' })
$Ui.ToSaves.Add_Click({ [void][IO.Directory]::CreateDirectory($Saves); Start-Process explorer.exe ('"{0}"' -f $Saves) })
$Ui.ToShortcut.Add_Click({ try { New-Shortcut ([Environment]::GetFolderPath('DesktopDirectory')); Show-HomeNote 'The shortcut is on your desktop.' } catch { Show-HomeNote ('No shortcut: ' + $_.Exception.Message) } })
if ($env:RECOMPLAUNCHER) { $Ui.ToShortcut.Visibility = 'Collapsed' }  # RecompLauncher makes shortcuts, and moves the game's folder
$Ui.SetupBack.Add_Click({ Show-Page 'Home'; Show-HomeNote '' })
$Ui.Install.Add_Click({ Start-Build })
$Ui.Retry.Add_Click({ Start-Build })
$Ui.Stop.Add_Click({ Stop-Build })
$Ui.ShowLog.Add_Click({
    $State.LogOpen = -not $State.LogOpen
    $Ui.LogBox.Visibility = if ($State.LogOpen) { 'Visible' } else { 'Collapsed' }
    if ($State.LogOpen) { Update-Log }
})
$Ui.OpenLogs.Add_Click({
    $text = Read-Tail $LogFile 30000
    $log = if (Test-Ready) { $LogFile } elseif ($text -match '(?m)^== 3 of 4') { Join-Path $Native 'port-ce.log' } elseif ($text -match '(?m)^== 2 of 4') { Join-Path $Native 'port-emp.log' } else { $LogFile }
    Start-Process notepad.exe ('"{0}"' -f $log)
})
$Ui.PickFiles.Add_Click({
    $d = New-Object Microsoft.Win32.OpenFileDialog -Property @{ Multiselect = $true; Title = 'Your disc images'; Filter = 'Disc images (*.iso, *.chd, *.cue, *.bin)|*.iso;*.chd;*.cue;*.bin|All files|*.*' }
    if ($d.ShowDialog($Window)) { Start-Search $d.FileNames }
})
$Ui.PickFolder.Add_Click({
    $d = New-Object Windows.Forms.FolderBrowserDialog -Property @{ Description = 'The folder your disc images are in'; ShowNewFolderButton = $false }
    if ($d.ShowDialog() -eq 'OK') { Start-Search @($d.SelectedPath) }
})
$Window.Add_DragOver({ param($s, $e) $e.Effects = if ($e.Data.GetDataPresent('FileDrop') -and -not $State.Build) { 'Copy' } else { 'None' }; $e.Handled = $true })
$Window.Add_Drop({ param($s, $e)
    if (-not $State.Build -and $e.Data.GetDataPresent('FileDrop')) { $what = [string[]]$e.Data.GetData('FileDrop'); if ($State.Page -ne 'Setup') { Show-Page 'Setup' }; Start-Search $what }
})
$Window.Add_Closing({ param($s, $e)
    if (-not $State.Build -or $State.Build.HasExited) { return }
    if ([Windows.MessageBox]::Show($Window, "The game is still being built. Stop it?`n`nWhat is done already is kept.", $Window.Title, 'YesNo', 'Question') -eq 'Yes') { Stop-Build } else { $e.Cancel = $true }
})
$timer = New-Object Windows.Threading.DispatcherTimer
$timer.Interval = [TimeSpan]::FromMilliseconds(500)
$timer.Add_Tick({
    try {
        if ($State.ArtTask -and $State.ArtTask.IsCompleted) { Complete-Art }
        if ($State.Search -and $State.Search.IsCompleted) { Complete-Search; Start-Art }
        if ($State.Build) { Step-Build }
        if ($State.Play) { Step-Play }
    } catch { [IO.File]::AppendAllText((Join-Path $Native 'launcher-problem.log'), "$(Get-Date -Format s) $($_.Exception.Message) $($_.ScriptStackTrace)`r`n") }
})
$timer.Start()
$flames = New-Object Windows.Threading.DispatcherTimer
$flames.Interval = [TimeSpan]::FromMilliseconds(50)
$flames.Add_Tick({ if ($Window.WindowState -ne 'Minimized') { Step-Fire } })
if ([Windows.SystemParameters]::ClientAreaAnimation) { $flames.Start() }  # still when Windows is told to show no animations
if ($State.ArtTask -and $State.ArtTask.Wait(1500)) { try { Complete-Art } catch { [IO.File]::AppendAllText((Join-Path $Native 'launcher-problem.log'), "$(Get-Date -Format s) $($_.Exception.Message)`r`n") } }  # mostly it is done by now, so nobody sees the plain window

if ($Look) { Show-Page 'Setup'; Start-Search $Look }
elseif ((Test-Built) -and (Test-Discs) -and -not (Test-Update)) { Show-Page 'Home'; Show-HomeNote '' }
else {
    Show-Page 'Setup'
    if (-not (Test-Discs)) { Start-Search @($Root) }  # the discs may lie beside the launcher
}
if ($env:PS2_WINDOW_BACK) { $Window.ShowActivated = $false } else { $Window.Add_ContentRendered({ [void]$Window.Activate() }) }
[void]$Window.ShowDialog()
