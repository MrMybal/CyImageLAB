param(
    [Parameter(Mandatory=$true)][string]$Assets,
    [Parameter(Mandatory=$true)][string]$TestExecutable,
    [Parameter(Mandatory=$true)][string]$Python,
    [string]$Version = '0.2.2'
)
$ErrorActionPreference = 'Stop'
$workspace = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..'))
$assetsPath = (Resolve-Path -LiteralPath $Assets).Path
$testBinary = (Resolve-Path -LiteralPath $TestExecutable).Path
$pythonBinary = (Resolve-Path -LiteralPath $Python).Path
$testRoot = Join-Path $workspace ('out/release-audit-' + $Version + '/windows-acceptance-' + [Guid]::NewGuid().ToString('N').Substring(0,8))
New-Item -ItemType Directory -Path $testRoot -Force | Out-Null
$savedEnvironment = @{}
foreach ($name in 'CYI_SANDBOX','CYI_TEST_NO_ELEVATION','LOCALAPPDATA') { $savedEnvironment[$name] = [Environment]::GetEnvironmentVariable($name) }
function Assert([bool]$Value, [string]$Message) { if (!$Value) { throw $Message }; Write-Output "PASS $Message" }
function Run-Engine([string]$File, [string[]]$Arguments) {
    $events = & $File --json @Arguments
    if ($LASTEXITCODE -ne 0) { throw ($events -join "`n") }
    $result = $events | ForEach-Object { $_ | ConvertFrom-Json } | Where-Object type -eq result | Select-Object -Last 1
    Assert ($result.code -eq 0) ($Arguments -join ' ')
    return $result
}
try {
    $env:CYI_SANDBOX = Join-Path $testRoot 'os'
    $env:CYI_TEST_NO_ELEVATION = '1'
    $env:LOCALAPPDATA = Join-Path $env:CYI_SANDBOX 'LocalAppData'
    $setup = Join-Path $assetsPath "CyImageLab-$Version-win-x64-setup.exe"
    $process = Start-Process -FilePath $setup -ArgumentList '--silent' -WindowStyle Hidden -PassThru
    Assert ($process.WaitForExit(120000) -and $process.ExitCode -eq 0) 'silent offline installation'
    $installed = Join-Path $env:LOCALAPPDATA 'Programs/CyImageLab'
    $engine = Join-Path $installed '_cyinstall/cyinstall.exe'
    Assert ((Get-Item (Join-Path $installed 'bin/CyImageLab.exe')).VersionInfo.FileVersion -eq $Version) 'installed executable version'
    Assert (@(Get-ChildItem -LiteralPath $env:CYI_SANDBOX -Recurse -Filter CyImageLab.lnk).Count -eq 1) 'Start Menu shortcut'
    $null = Run-Engine $engine @('verify')
    & $testBinary (Join-Path $installed 'bin/CyImageLab.exe')
    Assert ($LASTEXITCODE -eq 0) 'installed application starts and closes cleanly'
    & $pythonBinary (Join-Path $workspace 'app/tests/mcp_fixture.py') (Join-Path $installed 'bin/CyImageLabMCP.exe') --default-only
    Assert ($LASTEXITCODE -eq 0) 'installed MCP runtime'
    $profile = Join-Path $env:LOCALAPPDATA 'CyImageLab'
    New-Item -ItemType Directory -Path $profile -Force | Out-Null
    $sentinel = Join-Path $profile 'keep.txt'
    [IO.File]::WriteAllText($sentinel, 'Preserve user settings')
    $null = Run-Engine $engine @('--yes','uninstall')
    Assert ((Get-Content -LiteralPath $sentinel -Raw) -eq 'Preserve user settings') 'uninstall preserves user data'
    $portable = Join-Path $testRoot 'portable-original'
    [IO.Compression.ZipFile]::ExtractToDirectory((Join-Path $assetsPath "CyImageLab-$Version-win-x64-portable.zip"), $portable)
    $moved = Join-Path $testRoot 'Copie portable déplacée'
    foreach ($path in $portable,$moved) {
        $absolute = [IO.Path]::GetFullPath($path)
        if (!$absolute.StartsWith([IO.Path]::GetFullPath($testRoot) + [IO.Path]::DirectorySeparatorChar, [StringComparison]::OrdinalIgnoreCase)) { throw 'Move target escaped the test workspace' }
    }
    Move-Item -LiteralPath $portable -Destination $moved
    $portableEngine = Join-Path $moved '_cyinstall/cyinstall.exe'
    $null = Run-Engine $portableEngine @('verify')
    & $testBinary (Join-Path $moved 'bin/CyImageLab.exe')
    Assert ($LASTEXITCODE -eq 0) 'relocated portable application starts and closes cleanly'
    & $pythonBinary (Join-Path $workspace 'app/tests/mcp_fixture.py') (Join-Path $moved 'bin/CyImageLabMCP.exe') --default-only --native-profile
    Assert ($LASTEXITCODE -eq 0) 'relocated portable MCP runtime'
    Assert (Test-Path -LiteralPath (Join-Path $moved 'UserData/data/CyToolsCore')) 'portable runtime data stays in UserData'
    $null = Run-Engine $portableEngine @('verify')
    Write-Output "Windows release acceptance complete: $testRoot"
} finally {
    foreach ($name in $savedEnvironment.Keys) { [Environment]::SetEnvironmentVariable($name,$savedEnvironment[$name],'Process') }
}
