#requires -Version 5.1

# OD-5 D5: four-hour burn-in of the promoted tree on the Windows laptop.
#
# What it does, in order:
#   1. Configures + builds the OpenSSL host tree (Ninja, Release, vcpkg when
#      VCPKG_ROOT is set) — same toolchain setup as tools/msvc/msvcenv.bat,
#      which is why the env block below mirrors it.
#   2. Preflight: a 30 s single-host fleet run to fail fast on a broken build
#      before committing the laptop to four hours.
#   3. The soak: one pokox_load_bots run at the RC shape
#      (--bots 120 --hosts 6 --tick-hz 30, reconnect cycles on). The fleet
#      driver spawns the six pokox_host processes itself (direct children,
#      CreateProcess) and points each host's stdout at <LogDir>\host_<n>.log
#      (stats lines every 2 s per --stats-interval-sec), so the sampler reads
#      those logs rather than re-spawning hosts here.
#   4. Sampler: every 30 s, take the newest stats line from every host log,
#      compute the cumulative tick-p99 from its histogram (same math as
#      bot_fleet.cpp's tick_p99_from_log), and record RSS + handle count from
#      the Windows process object (the OD-8 soak precedent) into a CSV. The
#      CSV has two row kinds: host=host_N.log rows carry the parsed stats
#      line; host=proc rows carry rss_mb + handles for one live host pid.
#   5. Gates — the script exits nonzero when any of these trip:
#        - any err_* counter grows between consecutive samples
#        - any sample's tick-p99 exceeds the early-run baseline
#          (the max p99 seen during the first -BaselineMinutes) beyond
#          -TickP99ToleranceMs
#        - a host process disappears (died) or the fleet driver fails
#
# Venue note: written for the laptop (Windows PowerShell 5.1+). A VPS venue
# would run the same script under pwsh for the fleet/gating, but the RSS and
# handle columns come from the Windows process object and would need a
# different sampler there — adapt that section, not the gates.

param(
  [double]$Hours = 4,
  [string]$BuildDir = "build-burnin",
  [string]$OutDir = "",                     # default: artifacts\burnin-<timestamp>
  [int]$Bots = 120,
  [int]$Hosts = 6,
  [int]$SlotsPerHost = 1,
  [int]$TickHz = 30,
  [int]$ReconnectsPerBot = 2000,            # ~7 s per cycle: covers the full window
  [int]$BaselineMinutes = 30,               # early-run window that fixes the p99 baseline
  [int]$TickP99ToleranceMs = 0,             # extra ms a late sample may exceed the baseline by
  [int]$SampleSeconds = 30,
  [int]$SteadyHeadroomSec = 120,            # joins + summary time outside the steady window
  [string]$VcpkgRoot = $env:VCPKG_ROOT,
  [string[]]$ConfigureExtra = @(),          # extra cmake -D flags, e.g. OpenSSL hints
  [string[]]$ExtraPath = @(),               # extra PATH entries for runtime DLLs
  [switch]$FreshBuild,
  [switch]$SkipBuild,
  [switch]$SkipPreflight
)

$ErrorActionPreference = "Stop"
Set-StrictMode -Version 3

# --- paths -------------------------------------------------------------------

$repoRoot = (Resolve-Path (Join-Path $PSScriptRoot "..\..")).Path
Set-Location $repoRoot

$stamp = Get-Date -Format "yyyyMMdd-HHmmss"
if (-not $OutDir) { $OutDir = Join-Path $repoRoot "artifacts\burnin-$stamp" }
New-Item -ItemType Directory -Force -Path $OutDir | Out-Null
$hostLogDir = Join-Path $OutDir "hosts"
New-Item -ItemType Directory -Force -Path $hostLogDir | Out-Null

$summaryPath = Join-Path $OutDir "burnin-summary.txt"
$csvPath = Join-Path $OutDir "burnin-samples.csv"

# --- build (mirrors tools/msvc/msvcenv.bat, minus the hardcoded cd) ----------

$msvc = "C:\BuildTools\VC\Tools\MSVC\14.44.35207"
$sdk = "C:\Program Files (x86)\Windows Kits\10"
$sdkV = "10.0.26100.0"
$env:PATH = "$msvc\bin\Hostx64\x64;$sdk\bin\$sdkV\x64;$env:PATH"
$env:INCLUDE = "$msvc\include;$sdk\Include\$sdkV\ucrt;$sdk\Include\$sdkV\um;$sdk\Include\$sdkV\shared;$sdk\Include\$sdkV\winrt"
$env:LIB = "$msvc\lib\x64;$sdk\Lib\$sdkV\ucrt\x64;$sdk\Lib\$sdkV\um\x64"
$env:LIBPATH = $env:LIB
foreach ($p in $ExtraPath) { $env:PATH = "$p;$env:PATH" }   # runtime DLL dirs for host + bots

$cmake = Join-Path $env:LOCALAPPDATA "Microsoft\WinGet\Links\cmake.exe"
if (-not (Test-Path $cmake)) { $cmake = "cmake.exe" }

$commitSha = (git rev-parse HEAD).Trim()

if (-not $SkipBuild) {
  $cache = Join-Path $repoRoot "$BuildDir\CMakeCache.txt"
  if ((Test-Path $cache) -and -not $FreshBuild) {
    $sslInCache = Select-String -Path $cache -Pattern "POKO_WITH_OPENSSL:BOOL=ON" -Quiet
    if (-not $sslInCache) {
      throw "Build dir '$BuildDir' was configured without OpenSSL; pass -FreshBuild (or point -BuildDir at the vcpkg-OpenSSL tree from PR #60's smoke)."
    }
  }
  if ($FreshBuild -and (Test-Path $cache)) { Remove-Item -Recurse -Force (Join-Path $repoRoot $BuildDir) }

  $cfgArgs = @("-S", $repoRoot, "-B", (Join-Path $repoRoot $BuildDir), "-G", "Ninja",
    "-DCMAKE_BUILD_TYPE=Release", "-DCMAKE_CXX_STANDARD=20", "-DPOKO_WITH_OPENSSL=ON")
  if ($VcpkgRoot) {
    $cfgArgs += "-DCMAKE_TOOLCHAIN_FILE=$VcpkgRoot\scripts\buildsystems\vcpkg.cmake"
  }
  $cfgArgs += $ConfigureExtra

  & $cmake @cfgArgs 2>&1 | Tee-Object -FilePath (Join-Path $OutDir "build-configure.log")
  if ($LASTEXITCODE -ne 0) { throw "cmake configure failed (see build-configure.log)" }

  & $cmake --build (Join-Path $repoRoot $BuildDir) --target pokox_host pokox_load_bots --parallel 12 2>&1 |
    Tee-Object -FilePath (Join-Path $OutDir "build.log")
  if ($LASTEXITCODE -ne 0) { throw "cmake build failed (see build.log)" }
}

$hostExe = Join-Path $repoRoot "$BuildDir\pokox_host.exe"
$botsExe = Join-Path $repoRoot "$BuildDir\pokox_load_bots.exe"
foreach ($exe in @($hostExe, $botsExe)) {
  if (-not (Test-Path $exe)) { throw "missing binary: $exe" }
}

"burnin start=$(Get-Date -Format o) commit=$commitSha" | Set-Content $summaryPath

# --- helpers -----------------------------------------------------------------

# Parse one "stats tick_ms_hist=... ticks=... joins=... leaves=... err_* ... ccu=... sessions=... peers=..." line.
function Read-StatsLine {
  param([string]$Line)
  $fields = @{}
  foreach ($pair in ($Line -replace "^stats ", "").Split(" ")) {
    $kv = $pair.Split("=", 2)
    if ($kv.Count -eq 2) { $fields[$kv[0]] = $kv[1] }
  }
  # Cumulative tick-p99 from the histogram, same math as bot_fleet.cpp:
  # p99 is the smallest bucket index whose running count covers the top 1%
  # (the C++ truncates the 1% tail count, so floor here too).
  $total = [uint64]$fields["ticks"]
  $p99 = [long]0
  if ($total -gt 0) {
    $cutoff = $total - [uint64][math]::Floor(0.01 * [double]$total)
    $seen = [uint64]0
    foreach ($bucket in $fields["tick_ms_hist"].Split(",")) {
      $bc = $bucket.Split(":")
      if ($bc.Count -ne 2) { continue }
      $seen += [uint64]$bc[1]
      if ($seen -ge $cutoff) { $p99 = [long]$bc[0]; break }
    }
  }
  return [pscustomobject]@{
    ticks = $total
    joins = [uint64]$fields["joins"]
    leaves = [uint64]$fields["leaves"]
    p99 = $p99
    errMalformed = [uint64]$fields["err_malformed"]
    errUnauthenticated = [uint64]$fields["err_unauthenticated"]
    errSignIn = [uint64]$fields["err_sign_in"]
    errRejected = [uint64]$fields["err_rejected"]
    ccu = $fields["ccu"]
    sessions = [uint64]$fields["sessions"]
    peers = [uint64]$fields["peers"]
  }
}

# Newest stats line in a host log (the host emits one every 2 s).
function Read-LatestStats {
  param([string]$LogPath)
  if (-not (Test-Path $LogPath)) { return $null }
  $tail = Get-Content -Path $LogPath -Tail 5 -ErrorAction SilentlyContinue
  for ($i = $tail.Count - 1; $i -ge 0; $i--) {
    if ($tail[$i] -like "stats *") { return (Read-StatsLine -Line $tail[$i]) }
  }
  return $null
}

# The fleet driver's pokox_host children, with RSS and handle count from the
# Windows process object (the OD-8 run-soak precedent).
function Get-HostProcesses {
  param([int]$FleetPid)
  $procs = @{}
  $children = Get-CimInstance -ClassName Win32_Process -Filter "ParentProcessId=$FleetPid AND Name='pokox_host.exe'" -ErrorAction SilentlyContinue
  foreach ($c in $children) {
    $gp = Get-Process -Id $c.ProcessId -ErrorAction SilentlyContinue
    if ($gp) {
      $procs[$c.ProcessId] = @{ rssMb = [math]::Round($gp.WorkingSet64 / 1MB, 1); handles = $gp.HandleCount }
    }
  }
  return $procs
}

function Write-Summary {
  # Callers use the pipeline form ("text" | Write-Summary); without
  # ValueFromPipeline the piped string is silently dropped and the summary
  # gets an empty line instead of the message. Echo to console as well so an
  # unattended bridge run captures the verdict even if the file write fails.
  param([Parameter(ValueFromPipeline = $true)][string]$Text)
  process {
    Add-Content -Path $summaryPath -Value $Text
    Write-Host $Text
  }
}

# Start-Process on PS 5.1 joins -ArgumentList with spaces and never quotes,
# and the repo path ("Project Poko") contains a space — quote items here.
function Quote-Arg {
  param([string]$Item)
  if ($Item -match '[ "]') { return '"' + $Item + '"' }
  return $Item
}

function Invoke-Fleet {
  param([string[]]$FleetArgs, [string]$StdoutPath, [string]$StderrPath)
  $argLine = ($FleetArgs | ForEach-Object { Quote-Arg -Item $_ }) -join " "
  $fleet = Start-Process -FilePath $botsExe -ArgumentList $argLine -WindowStyle Hidden -PassThru `
    -RedirectStandardOutput $StdoutPath -RedirectStandardError $StderrPath
  $null = $fleet.Handle   # cache so ExitCode is readable after exit
  return $fleet
}

# --- preflight ---------------------------------------------------------------

if (-not $SkipPreflight) {
  "preflight: 20 bots, 1 host, 30 s steady" | Write-Summary
  $preflightLog = Join-Path $OutDir "preflight"
  New-Item -ItemType Directory -Force -Path $preflightLog | Out-Null
  $pf = Invoke-Fleet -FleetArgs @(
    $hostExe, "--bots", "20", "--hosts", "1", "--steady-seconds", "30",
    "--reconnects", "1", "--tick-hz", "$TickHz", "--max-tick-p99-ms", "0",
    "--log-dir", $preflightLog
  ) -StdoutPath (Join-Path $preflightLog "fleet.out") -StderrPath (Join-Path $preflightLog "fleet.err")
  if (-not $pf.WaitForExit(180000)) {   # the preflight run itself needs ~35 s
    $pf.Kill(); $pf.WaitForExit(10000) | Out-Null
    throw "preflight fleet hung past 180 s; killed"
  }
  if ($pf.ExitCode -ne 0) { throw "preflight fleet failed (exit $($pf.ExitCode)); see $preflightLog" }
  $pfStats = Read-LatestStats -LogPath (Join-Path $preflightLog "host_0.log")
  if ($null -eq $pfStats) { throw "preflight produced no stats line; sampler would be blind" }
  "preflight ok: ticks=$($pfStats.ticks) tick_p99=$($pfStats.p99)ms" | Write-Summary
}

# --- soak --------------------------------------------------------------------

$steadySeconds = [int][math]::Floor($Hours * 3600) - $SteadyHeadroomSec
if ($steadySeconds -lt 60) { throw "steady window too short: $steadySeconds s" }

$fleetArgs = @(
  $hostExe, "--bots", "$Bots", "--hosts", "$Hosts", "--steady-seconds", "$steadySeconds",
  "--reconnects", "$ReconnectsPerBot", "--tick-hz", "$TickHz",
  "--slots-per-host", "$SlotsPerHost", "--max-tick-p99-ms", "0",   # 0 = pure recording; the gates below own the verdict
  "--log-dir", $hostLogDir
)
"fleet args: pokox_load_bots $(($fleetArgs | ForEach-Object { Quote-Arg -Item $_ }) -join ' ')" | Write-Summary

"timestamp_iso,elapsed_s,host,pid,ticks,tick_p99_ms,joins,leaves,err_malformed,err_unauthenticated,err_sign_in,err_rejected,ccu,sessions,peers,rss_mb,handles" |
  Set-Content $csvPath

$fleet = Invoke-Fleet -FleetArgs $fleetArgs `
  -StdoutPath (Join-Path $OutDir "fleet.out") -StderrPath (Join-Path $OutDir "fleet.err")
"fleet pid=$($fleet.Id) start=$(Get-Date -Format o)" | Write-Summary

$started = Get-Date
$baselineSec = $BaselineMinutes * 60
$nextSample = $started.AddSeconds($SampleSeconds)

# Per-host tracking state, keyed by log name.
$state = @{}
for ($h = 0; $h -lt $Hosts; $h++) {
  $state["host_$h.log"] = @{
    prev = $null            # previous sample's stats, for the err-growth gate
    baselineP99 = [long]-1  # max p99 observed inside the baseline window
  }
}
$gateTripped = $null

try {
  while ($true) {
    if ($fleet.HasExited) { break }
    $now = Get-Date
    if ($now -ge $nextSample) {
      $nextSample = $nextSample.AddSeconds($SampleSeconds)
      $elapsed = [int]($now - $started).TotalSeconds
      $liveProcs = Get-HostProcesses -FleetPid $fleet.Id

      foreach ($entry in $state.GetEnumerator()) {
        $name = $entry.Key
        $s = $entry.Value
        $stats = Read-LatestStats -LogPath (Join-Path $hostLogDir $name)
        if ($null -eq $stats) { continue }   # no stats line yet (first seconds)

        # err-growth gate: counters are cumulative, so any increase trips.
        if ($null -ne $s.prev) {
          foreach ($counter in @("errMalformed", "errUnauthenticated", "errSignIn", "errRejected")) {
            if ($stats.$counter -gt $s.prev.$counter -and -not $gateTripped) {
              $gateTripped = "err growth: $name $counter $($s.prev.$counter) -> $($stats.$counter) at ${elapsed}s"
            }
          }
        }

        # tick-p99 baseline gate: baseline = max p99 over the early window.
        if ($elapsed -le $baselineSec) {
          if ($stats.p99 -gt $s.baselineP99) { $s.baselineP99 = $stats.p99 }
        } elseif ($stats.p99 -gt ($s.baselineP99 + $TickP99ToleranceMs) -and -not $gateTripped) {
          $gateTripped = "tick-p99 regression: $name p99=$($stats.p99)ms > baseline $($s.baselineP99)ms (+$TickP99ToleranceMs tol) at ${elapsed}s"
        }

        $s.prev = $stats
        "$($now.ToString("o")),$elapsed,$name,,$($stats.ticks),$($stats.p99),$($stats.joins),$($stats.leaves),$($stats.errMalformed),$($stats.errUnauthenticated),$($stats.errSignIn),$($stats.errRejected),$($stats.ccu),$($stats.sessions),$($stats.peers),," |
          Add-Content $csvPath
      }

      # RSS + handle rows for the live host processes (pid-keyed rows).
      foreach ($p in $liveProcs.GetEnumerator()) {
        "$($now.ToString("o")),$elapsed,proc,$($p.Key),,,,,,,,,,$($p.Value.rssMb),$($p.Value.handles)" |
          Add-Content $csvPath
      }

      if ($liveProcs.Count -lt $Hosts -and $elapsed -gt 60 -and -not $gateTripped) {
        $gateTripped = "host processes: expected $Hosts, found $($liveProcs.Count) at ${elapsed}s"
      }

      if ($null -ne $gateTripped) { break }
    }
    Start-Sleep -Seconds 5
  }
}
finally {
  # Never leave the fleet or its hosts behind on the laptop.
  if ($fleet -and -not $fleet.HasExited) {
    $fleet.Kill(); $fleet.WaitForExit(10000) | Out-Null
  }
  Get-CimInstance -ClassName Win32_Process -Filter "Name='pokox_host.exe'" -ErrorAction SilentlyContinue |
    Where-Object { $_.CommandLine -and $_.CommandLine -like "*$hostLogDir*" } |
    ForEach-Object { Stop-Process -Id $_.ProcessId -Force -ErrorAction SilentlyContinue }
}

$fleet.Refresh()
$fleetExit = $fleet.ExitCode
"fleet end=$(Get-Date -Format o) exit=$fleetExit" | Write-Summary

# --- verdict -----------------------------------------------------------------

$fleetOut = Get-Content (Join-Path $OutDir "fleet.out") -Raw -ErrorAction SilentlyContinue
$fleetOk = ($null -ne $fleetOut) -and ($fleetOut -match "LOAD_BOTS_OK")
$dur = [int]((Get-Date) - $started).TotalSeconds

"duration_s=$dur" | Write-Summary
if ($gateTripped) {
  "GATE_FAIL: $gateTripped" | Write-Summary
  exit 1
}
if ($fleetExit -ne 0 -or -not $fleetOk) {
  "FLEET_FAIL: exit=$fleetExit LOAD_BOTS_OK=$fleetOk" | Write-Summary
  exit 1
}
"BURNIN_OK duration_s=$dur csv=$csvPath" | Write-Summary
exit 0
