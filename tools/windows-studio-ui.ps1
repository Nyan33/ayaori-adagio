# SPDX-License-Identifier: AGPL-3.0-only
# Adapted from the Ayaori Vesper Veil native Windows UI verification.
param(
    [Parameter(Mandatory=$true)] [string] $Studio,
    [Parameter(Mandatory=$true)] [string] $Bundle,
    [Parameter(Mandatory=$true)] [string] $Output
)
$ErrorActionPreference = 'Stop'
if ($env:GITHUB_ACTIONS -ne 'true') { throw 'This UI fixture is for an isolated CI Windows profile only.' }
$Studio = (Resolve-Path $Studio).Path
$Bundle = (Resolve-Path $Bundle).Path
$Output = (New-Item -ItemType Directory -Force $Output).FullName
Add-Type -AssemblyName System.Drawing,UIAutomationClient,UIAutomationTypes,System.Windows.Forms
Add-Type @'
using System;
using System.Runtime.InteropServices;
public static class AdagioNative {
    [StructLayout(LayoutKind.Sequential)] public struct Point {public int x,y; public Point(int a,int b){x=a;y=b;}}
    [StructLayout(LayoutKind.Sequential)] public struct Rect {public int l,t,r,b;}
    [StructLayout(LayoutKind.Sequential)] struct Mouse {public int x,y; public uint data,flags,time; public IntPtr extra;}
    [StructLayout(LayoutKind.Sequential)] struct Input {public uint type; public Mouse mouse;}
    [DllImport("user32.dll")] public static extern bool SetProcessDPIAware();
    [DllImport("user32.dll")] public static extern IntPtr FindWindowW([MarshalAs(UnmanagedType.LPWStr)]string kind,[MarshalAs(UnmanagedType.LPWStr)]string title);
    [DllImport("user32.dll")] public static extern IntPtr GetForegroundWindow();
    [DllImport("user32.dll")] public static extern IntPtr WindowFromPoint(Point p);
    [DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr h,out uint p);
    [DllImport("user32.dll")] public static extern bool GetClientRect(IntPtr h,out Rect r);
    [DllImport("user32.dll")] public static extern bool ClientToScreen(IntPtr h,ref Point p);
    [DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr h);
    [DllImport("user32.dll")] public static extern bool IsWindowVisible(IntPtr h);
    [DllImport("user32.dll")] public static extern bool SetCursorPos(int x,int y);
    [DllImport("user32.dll")] public static extern bool SetWindowPos(IntPtr h,IntPtr after,int x,int y,int w,int hgt,uint flags);
    [DllImport("user32.dll")] static extern uint SendInput(uint count,Input[] data,int size);
    public static uint Pid(IntPtr h) {uint id; GetWindowThreadProcessId(h,out id);return id;}
    public static IntPtr FindNamed(string title) {return FindWindowW(null,title);}
    public static bool MouseEvent(uint flags) {
        return SendInput(1,new Input[]{new Input{type=0,mouse=new Mouse{flags=flags}}},Marshal.SizeOf(typeof(Input)))==1;
    }
}
'@
[void][AdagioNative]::SetProcessDPIAware()
$proc = Start-Process -FilePath $Studio -WorkingDirectory (Split-Path $Studio) -PassThru
function Elements {
    foreach ($top in [System.Windows.Automation.AutomationElement]::RootElement.FindAll(
            [System.Windows.Automation.TreeScope]::Children,
            [System.Windows.Automation.Condition]::TrueCondition)) {
        try {
            if ($top.Current.ProcessId -ne $proc.Id) { continue }
            $top
            foreach ($child in $top.FindAll([System.Windows.Automation.TreeScope]::Descendants,
                                            [System.Windows.Automation.Condition]::TrueCondition)) { $child }
        } catch [System.Windows.Automation.ElementNotAvailableException] { }
    }
}
function Find-UI([string] $pattern,[string] $kind='', [int] $ms=15000) {
    $clock=[Diagnostics.Stopwatch]::StartNew()
    do {
        foreach ($el in Elements) {
            try {
                $c=$el.Current
                if (!$c.IsOffscreen -and $c.IsEnabled -and ($c.Name -replace '&','') -match $pattern -and
                    (!$kind -or $c.ControlType.ProgrammaticName -eq "ControlType.$kind") -and
                    $c.BoundingRectangle.Width -ge 5 -and $c.BoundingRectangle.Height -ge 5) { return $el }
            } catch [System.Windows.Automation.ElementNotAvailableException] { }
        }
        if ($proc.HasExited) { throw "Studio exited before UI step '$pattern': $($proc.ExitCode)" }
        Start-Sleep -Milliseconds 100
    } while ($clock.ElapsedMilliseconds -lt $ms)
    return $null
}
function Require-UI([string] $pattern,[string] $kind='') {
    $probe=Find-UI $pattern $kind
    if (!$probe) { throw "No usable Studio $kind control matching '$pattern'" }
    return $probe
}
function Move-To([int]$x,[int]$y) {
    if ([AdagioNative]::Pid([AdagioNative]::WindowFromPoint([AdagioNative+Point]::new($x,$y))) -ne $proc.Id) {
        throw "The input point ($x,$y) is not over the tested Studio process."
    }
    if (![AdagioNative]::SetCursorPos($x,$y)) { throw 'Cannot move the input cursor' }
}
function Mouse([uint32]$flag) {
    if (![AdagioNative]::MouseEvent($flag)) { throw 'Windows rejected SendInput' }
}
function Click-Control($item) {
    $b=$item.Current.BoundingRectangle
    $label=$item.Current.Name
    $x=[int]($b.Left+$b.Width*.5); $y=[int]($b.Top+$b.Height*.5)
    $hit=[AdagioNative]::Pid([AdagioNative]::WindowFromPoint([AdagioNative+Point]::new($x,$y)))
    if ($hit -ne $proc.Id -and $label -in @('Apply and rescan','Export')) {
        if ([AdagioNative]::Pid([AdagioNative]::GetForegroundWindow()) -ne $proc.Id) { throw 'Studio lost input focus' }
        $item.GetCurrentPattern([System.Windows.Automation.InvokePattern]::Pattern).Invoke()
        Write-Host "Invoked Studio action through accessibility (pointer occluded): $label"
        return
    }
    Move-To $x $y
    Mouse 2
    Mouse 4
    Write-Host "Clicked Studio control: $label"
}
function Enter-Value($item,[string]$text) {
    $vp=$item.GetCurrentPattern([System.Windows.Automation.ValuePattern]::Pattern)
    $vp.SetValue($text)
}
function Find-Panel {
    # The Qt top-level window exposes an accessibility name that is distinct
    # from its title bar. Take the real HWND instead of guessing its Qt class.
    $a=Find-UI '^Adagio felt piano$' 'Window' 10000
    if ($a) {
        $h=[IntPtr]$a.Current.NativeWindowHandle
        if ($h -and [AdagioNative]::Pid($h) -eq $proc.Id -and [AdagioNative]::IsWindowVisible($h)) { return $h }
    }
    # Null has to be passed inside managed code: PowerShell can marshal a null
    # string argument as an empty class name instead of a native null pointer.
    $h=[AdagioNative]::FindNamed('Adagio')
    if ($h -and [AdagioNative]::Pid($h) -eq $proc.Id -and [AdagioNative]::IsWindowVisible($h)) { return $h }
    throw 'Studio did not expose a visible native Adagio HWND.'
}
function Frame-Geometry($panel) {
    $r=New-Object 'AdagioNative+Rect'
    $p=[AdagioNative+Point]::new(0,0)
    if (![AdagioNative]::GetClientRect($panel,[ref]$r) -or ![AdagioNative]::ClientToScreen($panel,[ref]$p) -or
        $r.r -lt 590 -or $r.b -lt 370) { throw 'Unusable panel geometry' }
    $scale=[Math]::Min($r.r/1040,$r.b/646)
    [pscustomobject]@{x=$p.x;y=$p.y;w=$r.r;h=$r.b;s=$scale;dx=($r.r-1040*$scale)/2;dy=($r.b-646*$scale)/2}
}
function Panel-Point($g,[double]$x,[double]$y) {
    Move-To ([int]($g.x+$g.dx+$g.s*$x)) ([int]($g.y+$g.dy+$g.s*$y))
}
function Capture($g,[string]$name) {
    # Capture only the app's client rectangle and reject uniformly blank frames.
    $img=[Drawing.Bitmap]::new([int]$g.w,[int]$g.h)
    $gfx=[Drawing.Graphics]::FromImage($img)
    try { $gfx.CopyFromScreen($g.x,$g.y,0,0,$img.Size) } finally { $gfx.Dispose() }
    $img.Save((Join-Path $Output "$name.png"),[Drawing.Imaging.ImageFormat]::Png)
    return $img
}
function Difference($a,$b,$g,[int]$x0,[int]$x1,[int]$y0,[int]$y1) {
    $n=0;$d=0;$colors=[Collections.Generic.HashSet[int]]::new()
    for ($y=$y0;$y -lt $y1;$y+=8) {
        for ($x=$x0;$x -lt $x1;$x+=8) {
            $xx=[int]($g.dx+$g.s*$x);$yy=[int]($g.dy+$g.s*$y)
            $u=$a.GetPixel($xx,$yy);$v=$b.GetPixel($xx,$yy)
            [void]$colors.Add($u.ToArgb());$n++
            if ([Math]::Abs($u.R-$v.R)+[Math]::Abs($u.G-$v.G)+[Math]::Abs($u.B-$v.B) -gt 48) { $d++ }
        }
    }
    [pscustomobject]@{samples=$n;changed=$d;colors=$colors.Count}
}
try {
    $intro=Find-UI '^Skip setup$' 'Button' 9000
    if ($intro) { Click-Control $intro }
    $options=Find-UI '^Options$' 'MenuItem' 700
    if (!$options) {
        Click-Control (Require-UI '^Main menu$' 'Button')
        $options=Require-UI '^Options$' 'MenuItem'
    }
    Click-Control $options
    Click-Control (Require-UI '^Plug-in folders' 'MenuItem')
    Enter-Value (Require-UI '^Folder path$' 'Edit') (Split-Path $Bundle)
    Click-Control (Require-UI '^Add$' 'Button')
    Click-Control (Require-UI '^Apply and rescan$' 'Button')
    [void](Require-UI '^Add instrument track$' 'Button')
    if ([AdagioNative]::Pid([AdagioNative]::GetForegroundWindow()) -ne $proc.Id) { throw 'Studio lost input focus after options' }
    [System.Windows.Forms.SendKeys]::SendWait('^+t')
    $pickerSearch=Find-UI '^Search plug-in names$' 'Edit' 3000
    if (!$pickerSearch) {
        $addTrack=Require-UI '^Add instrument track$' 'Button'
        $addTrack.GetCurrentPattern([System.Windows.Automation.InvokePattern]::Pattern).Invoke()
        $pickerSearch=Require-UI '^Search plug-in names$' 'Edit'
    }
    Enter-Value $pickerSearch 'Adagio'
    Click-Control (Require-UI '^Adagio' 'ListItem')
    Click-Control (Require-UI '^(Add track|Add instrument track)$' 'Button')
    Click-Control (Require-UI '^Also allow this editor$' 'CheckBox')
    Click-Control (Require-UI '^Remember this exact installation' 'CheckBox')
    Click-Control (Require-UI '^Trust and load$' 'Button')
    $panel=Find-Panel
    if (![AdagioNative]::SetWindowPos($panel,[IntPtr]::Zero,8,7,980,647,0x0044)) {
        throw 'Cannot frame the real native plugin window'
    }
    [void][AdagioNative]::SetForegroundWindow($panel)
    Start-Sleep -Milliseconds 300
    if ([AdagioNative]::GetForegroundWindow() -ne $panel) { throw 'Native plugin did not receive focus' }
    $geo=Frame-Geometry $panel
    $before=Capture $geo 'editor-before'
    # Qt custom controls: verify a rendered keyboard press, then a state change.
    Panel-Point $geo 465 623
    Mouse 2
    try { Start-Sleep -Milliseconds 100; $held=Capture $geo 'editor-key-held' } finally { Mouse 4 }
    $key=Difference $before $held $geo 420 505 557 633
    Write-Host "Key: $($key.changed)/$($key.samples) keyboard samples changed"
    if ($key.changed -lt 6) { throw 'No rendered keyboard press' }
    Panel-Point $geo 79 476; Mouse 2
    Panel-Point $geo 79 407; Start-Sleep -Milliseconds 110; Mouse 4
    Start-Sleep -Milliseconds 250
    $edited=Capture $geo 'editor-knob-edited'
    $knobD=Difference $before $edited $geo 27 131 430 523
    Write-Host "Knob: $($knobD.changed)/$($knobD.samples) samples changed"
    if ($knobD.colors -lt 20 -or $knobD.changed -lt 4) { throw 'Native knob did not visibly change' }
    # Alt+F4 is sent only after confirming the foreground window is the native pad.
    if ([AdagioNative]::GetForegroundWindow() -ne $panel) { throw 'Native editor lost focus' }
    [System.Windows.Forms.SendKeys]::SendWait('%{F4}')
    Start-Sleep -Milliseconds 220
    if ($proc.HasExited -or [AdagioNative]::IsWindowVisible($panel)) { throw 'Native close behavior failed' }
    Write-Host 'PASS: original shipped Studio executable, real separate Qt MSVC window, keyboard input, Tone drag, close'
    # Avoid coordinates in Piano Roll: create a fixed original note pattern as
    # a normal project, then use the released DAW's standard export dialog.
    $m=Get-Content (Join-Path $Bundle 'manifest.json') -Raw | ConvertFrom-Json
    $songPath=Join-Path $Output 'Adagio Windows QA.ayaori'
    $sampleProject=Get-Content (Join-Path $PSScriptRoot 'windows-adagio-fixture.ayaori') -Raw
    [IO.File]::WriteAllText($songPath,$sampleProject.Replace('@PLUGIN-SHA@',$m.sha256),[Text.UTF8Encoding]::new($false))
    $proc.Kill()
    $proc.WaitForExit()
    $proc=Start-Process -FilePath $Studio -WorkingDirectory (Split-Path $Studio) -ArgumentList ('"'+$songPath+'"') -PassThru
    $loaded=Require-UI '^Adagio Windows QA' 'Window'
    if ([AdagioNative]::Pid([AdagioNative]::GetForegroundWindow()) -ne $proc.Id) { throw 'Fixture did not get focus' }
    [System.Windows.Forms.SendKeys]::SendWait('^+r')
    $wav=Join-Path $Output 'studio-adagio.wav'
    Enter-Value (Require-UI '^Export destination$' 'Edit') $wav
    Click-Control (Require-UI '^Export$' 'Button')
    $wait=[Diagnostics.Stopwatch]::StartNew()
    while (!(Test-Path $wav -PathType Leaf) -and $wait.ElapsedMilliseconds -lt 25000) { Start-Sleep -Milliseconds 100 }
    if (!(Test-Path $wav -PathType Leaf)) { throw 'Studio did not export the WAV' }
    $bytes=[IO.File]::ReadAllBytes($wav)
    if ($bytes.Length -lt 100000 -or [Text.Encoding]::ASCII.GetString($bytes,0,4) -ne 'RIFF' -or
        [Text.Encoding]::ASCII.GetString($bytes,8,4) -ne 'WAVE') { throw 'Expected a full Studio WAV' }
    $offset=12;$peak=0.0;$rate=0;$channel=0;$bits=0;$fmt=0;$source=0;$offsetData=0
    while ($offset+8 -le $bytes.Length) {
        $key=[Text.Encoding]::ASCII.GetString($bytes,$offset,4)
        $n=[BitConverter]::ToUInt32($bytes,$offset+4)
        if ($offset+8+$n -gt $bytes.Length) { throw 'Truncated WAV chunk' }
        if ($key -eq 'fmt ') {
            if ($n -lt 16) { throw 'Short WAV format chunk' }
            $fmt=[BitConverter]::ToUInt16($bytes,$offset+8)
            $channel=[BitConverter]::ToUInt16($bytes,$offset+10)
            $rate=[BitConverter]::ToUInt32($bytes,$offset+12)
            $bits=[BitConverter]::ToUInt16($bytes,$offset+22)
            if ($fmt -eq 65534 -and $n -ge 40) { $fmt=[BitConverter]::ToUInt16($bytes,$offset+32) }
        }
        if ($key -eq 'data') {
            if ($channel -ne 2 -or $rate -ne 48000 -or $bits -notin 16,24,32) { throw 'Unexpected Studio WAV format' }
            $stride=$bits/8;$source=$n;$offsetData=$offset+8
            for($i=$offset+8;$i -lt $offset+8+$n;$i+=$stride) {
                if ($bits -eq 16 -and $fmt -eq 1) { $v=[BitConverter]::ToInt16($bytes,$i)/32768.0 }
                elseif ($bits -eq 24 -and $fmt -eq 1) {
                    $v=[BitConverter]::ToInt32([byte[]]@(0,$bytes[$i],$bytes[$i+1],$bytes[$i+2]),0)/2147483648.0
                }
                elseif ($bits -eq 32 -and $fmt -eq 3) { $v=[BitConverter]::ToSingle($bytes,$i) }
                else { throw 'Unsupported Studio WAV encoding' }
                if ([Double]::IsNaN($v) -or [Double]::IsInfinity($v)) { throw 'Non-finite Studio output' }
                $peak=[Math]::Max($peak,[Math]::Abs($v))
            }
            break
        }
        $offset+=8+$n+($n%2)
    }
    if (!$source -or $peak -lt 0.02 -or $peak -gt 1.0) { throw "Silent or invalid Studio PCM, peak=$peak" }
    if ($bits -eq 16 -and $fmt -eq 1) {
        # The first 250 ms contain no notes; no fallback signal can start early.
        $silentMax=0
        for ($i=$offsetData; $i -lt $offsetData+(48000*4/4); $i+=2) {
            $silentMax=[Math]::Max($silentMax,[Math]::Abs([int][BitConverter]::ToInt16($bytes,$i)))
        }
        if ($silentMax -gt 3) { throw "Unexpected audio ahead of the first piano notes: $silentMax" }
        Write-Host "Verified silence in the first 250 ms, peak PCM16 $silentMax"
    }
    Write-Host "PASS: exact official Studio exports audible-level stereo PCM from this Windows plug-in, 48 kHz, peak=$peak bytes=$source"

} catch {
    Elements | ForEach-Object {
        try { "$($_.Current.ControlType.ProgrammaticName) | $($_.Current.Name) | $($_.Current.AutomationId)" } catch {}
    } | Set-Content (Join-Path $Output 'studio-accessibility-at-failure.txt')
    throw
} finally {
    if (!$proc.HasExited) { $proc.Kill(); $proc.WaitForExit() }
}
