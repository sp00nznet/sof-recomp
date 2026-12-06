# tools/vmrun.ps1: one headless, muted run on a netlab test VM, started over
# SSH. The game is at -Game, the host at -Exe; the five module copies go in
# <Game>\_lift on the first run. The host's own arguments are read from
# <Out>\<Name>.args (one line: quoting through ssh mangles them). Output goes
# to <Out>\<Name>.log (and the --shot files it names); the run is stopped
# after -Secs whatever happens.
#   powershell -File vmrun.ps1 -Name boot -Secs 90
param([string]$Name = 'run', [int]$Secs = 90,
      [string]$Game = 'C:\netlab\sofgame', [string]$Exe = 'C:\netlab\sof-run\sof.exe',
      [string]$Out = 'C:\netlab\sof-run')
$env:PCRECOMP_MUTE = '1'
$env:GALLIUM_DRIVER = 'llvmpipe'   # Mesa (--opengl): its software rasteriser, not D3D12 over WARP
$lift = Join-Path $Game '_lift'
if (-not (Test-Path $lift)) {
    New-Item -ItemType Directory $lift | Out-Null
    foreach ($m in 'SoF.exe', 'ref_gl.dll', 'Defsnd.dll', 'base\gamex86.dll', 'base\player.dll') {
        Copy-Item (Join-Path $Game $m) $lift
    }
}
$log = Join-Path $Out "$Name.log"
$extra = ''
$argFile = Join-Path $Out "$Name.args"
if (Test-Path $argFile) { $extra = (Get-Content $argFile -Raw).Trim() }
$a = "--run --headless --game `"$Game`" --modules `"$lift`" $extra"
$p = Start-Process -FilePath $Exe -ArgumentList $a -WorkingDirectory $Out -PassThru -NoNewWindow `
     -RedirectStandardOutput $log -RedirectStandardError "$log.err"
if (-not $p.WaitForExit($Secs * 1000)) {
    Add-Content $log "[vmrun] still running after $Secs s: stopped"
}
# The host and its relaunched children (the headless desktop, the held image).
Get-Process sof -ErrorAction SilentlyContinue | Stop-Process -Force -ErrorAction SilentlyContinue
Add-Content $log "[vmrun] exit $($p.ExitCode)"
