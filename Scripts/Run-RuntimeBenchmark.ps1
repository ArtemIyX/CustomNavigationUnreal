param(
    [Parameter(Mandatory)][string]$EditorExe,
    [Parameter(Mandatory)][string]$Project,
    [ValidateRange(1, 100)][int]$Runs = 3,
    [string]$OutputDirectory
)

$ErrorActionPreference = 'Stop'
$EditorExe = (Resolve-Path -LiteralPath $EditorExe).Path
$Project = (Resolve-Path -LiteralPath $Project).Path
if (-not $OutputDirectory) {
    $projectDirectory = Split-Path -Parent $Project
    $stamp = [DateTime]::UtcNow.ToString('yyyyMMdd-HHmmss')
    $OutputDirectory = Join-Path $projectDirectory "Saved/NavigationBenchmarks/$stamp"
}
$OutputDirectory = (New-Item -ItemType Directory -Path $OutputDirectory -Force).FullName
$culture = [System.Globalization.CultureInfo]::InvariantCulture
$benchmarkTest = 'NavigationBenchmarks.Runtime'
$pattern = 'NAVBENCH scene=(\d+x\d+) metric=(\w+) n=(\d+) p50_ms=([\d.]+) p95_ms=([\d.]+) p99_ms=([\d.]+) max_ms=([\d.]+)'
$rows = [System.Collections.Generic.List[object]]::new()

for ($run = 1; $run -le $Runs; $run++) {
    $runDirectory = Join-Path $OutputDirectory ("run-{0:D2}" -f $run)
    if (Test-Path -LiteralPath $runDirectory) {
        throw "Benchmark run directory already exists. Choose a fresh output directory. $runDirectory"
    }
    New-Item -ItemType Directory -Path $runDirectory | Out-Null
    $logPath = Join-Path $runDirectory 'editor.log'
    $reportPath = Join-Path $runDirectory 'report'
    $savedPath = Join-Path $runDirectory 'user'

    $editorArgs = @(
        $Project, "-ExecCmds=Automation RunTests $benchmarkTest", '-TestExit=Automation Test Queue Empty',
        '-unattended', '-nullrhi', '-nosound', '-nosplash', '-nopause', '-NoLiveCoding',
        "-abslog=$logPath", "-ReportOutputPath=$reportPath", "-UserDir=$savedPath"
    )
    & $EditorExe @editorArgs | Out-Null
    $editorExit = $LASTEXITCODE
    $reportFile = Join-Path $reportPath 'index.json'
    if ($editorExit -ne 0 -or -not (Test-Path -LiteralPath $reportFile -PathType Leaf)) {
        throw "Benchmark editor did not finish normally (exit $editorExit). See $logPath"
    }

    $report = Get-Content -LiteralPath $reportFile -Raw | ConvertFrom-Json
    $test = @($report.tests | Where-Object { $_.fullTestPath -eq $benchmarkTest })
    if ($test.Count -ne 1 -or $test[0].state -ne 'Success') {
        throw "Unreal did not report benchmark success. See $reportFile"
    }

    $seen = @{}
    foreach ($match in (Select-String -LiteralPath $logPath -Pattern $pattern)) {
        $fields = $match.Matches[0].Groups
        $key = "$($fields[1].Value)/$($fields[2].Value)"
        if ($seen.ContainsKey($key)) { continue }
        $seen[$key] = $true
        $rows.Add([PSCustomObject]@{
            Run = $run
            Scene = $fields[1].Value
            Metric = $fields[2].Value
            Samples = [int]$fields[3].Value
            P50Ms = [double]::Parse($fields[4].Value, $culture)
            P95Ms = [double]::Parse($fields[5].Value, $culture)
            P99Ms = [double]::Parse($fields[6].Value, $culture)
            MaxMs = [double]::Parse($fields[7].Value, $culture)
        })
    }

    if ($seen.Count -eq 0) {
        throw "The benchmark produced no timing records. See $logPath"
    }
    Write-Output "Benchmark run $run of $Runs passed ($($seen.Count) timing series)."
}

$csvPath = Join-Path $OutputDirectory 'runtime-benchmark.csv'
$rows | Export-Csv -LiteralPath $csvPath -NoTypeInformation -Encoding UTF8
Write-Output "Benchmark statistics saved to $csvPath"
