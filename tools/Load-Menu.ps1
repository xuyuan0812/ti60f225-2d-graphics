param([string]$Elf='', [string]$OpenOcd='', [string]$Gdb='')
$ErrorActionPreference = 'Stop'
$projectRoot = Split-Path -Parent $PSScriptRoot
if (!$Elf) { $Elf = Join-Path $projectRoot 'firmware/application.elf' }
$elfPath = (Resolve-Path -LiteralPath $Elf).Path.Replace('\','/')
if (!(Test-Path -LiteralPath $elfPath -PathType Leaf)) { throw 'ELF file required' }
if (!$OpenOcd) {
    if ($env:RISCV_IDE_HOME) { $OpenOcd=Join-Path $env:RISCV_IDE_HOME 'openocd/bin/openocd.exe' }
    else { $OpenOcd=(Get-Command openocd -ErrorAction Stop).Source }
}
if (!$Gdb) {
    if ($env:RISCV_IDE_HOME) { $Gdb=Join-Path $env:RISCV_IDE_HOME 'toolchain/bin/riscv-none-elf-gdb.exe' }
    else { $Gdb=(Get-Command riscv-none-elf-gdb -ErrorAction Stop).Source }
}

foreach ($tool in @($OpenOcd,$Gdb)) {
    if (!(Test-Path -LiteralPath $tool -PathType Leaf)) { throw "Tool file required: $tool" }
}
function Get-GdbListener {
    Get-NetTCPConnection -State Listen -ErrorAction Stop | Where-Object { $_.LocalPort -eq 3333 }
}
if (@(Get-GdbListener).Count) {
    throw 'Port 3333 is occupied. Close the existing debugger or service before loading.'
}
$runtimeDir = Join-Path $projectRoot 'runtime'
[IO.Directory]::CreateDirectory($runtimeDir) | Out-Null
$debugProcess = $null
$pidPath = Join-Path $runtimeDir 'openocd.pid'
try {
    $configPath = Join-Path $PSScriptRoot 'openocd.cfg'
    $debugProcess = Start-Process -FilePath $OpenOcd -ArgumentList ('-s "' + $PSScriptRoot + '" -f "' + $configPath + '"') -WorkingDirectory $projectRoot -WindowStyle Hidden -PassThru -RedirectStandardOutput (Join-Path $runtimeDir 'openocd.stdout.log') -RedirectStandardError (Join-Path $runtimeDir 'openocd.stderr.log')
    $debugProcess.Id | Set-Content -LiteralPath $pidPath
    $deadline = [DateTime]::UtcNow.AddSeconds(10)
    do {
        $debugProcess.Refresh()
        if ($debugProcess.HasExited) { throw 'OpenOCD exited; see runtime/openocd.stderr.log' }
        $listeners = @(Get-GdbListener)
        if ($listeners.Count) {
            if (@($listeners | Where-Object { $_.OwningProcess -ne $debugProcess.Id }).Count) {
                throw 'Port 3333 belongs to another process; loading stopped.'
            }
            break
        }
        Start-Sleep -Milliseconds 100
    } while ([DateTime]::UtcNow -lt $deadline)
    if (!$listeners.Count) { throw 'OpenOCD GDB port timeout; see runtime/openocd.stderr.log' }

    $scriptPath = Join-Path $runtimeDir 'load-menu.gdb'
    $commands = @('set pagination off','set confirm off','set architecture riscv:rv32','set remotetimeout 10',('file "' + $elfPath + '"'),'target remote localhost:3333','monitor reset','monitor halt','load','set $pc = 0x1000','set $mie = 0','set $mstatus = 0','monitor resume','disconnect','quit')
    [IO.File]::WriteAllLines($scriptPath,$commands,[Text.UTF8Encoding]::new($false))
    & $Gdb -nx -batch -x $scriptPath
    if ($LASTEXITCODE -ne 0) { throw 'Application load failed' }
} finally {
    if ($debugProcess) {
        $debugProcess.Refresh()
        if (!$debugProcess.HasExited) {
            Stop-Process -InputObject $debugProcess -Force
            $debugProcess.WaitForExit()
        }
        Remove-Item -LiteralPath $pidPath -Force -ErrorAction SilentlyContinue
    }
}
Write-Host 'Application running; debugger stopped and JTAG interface released.'
