param(
    [Parameter(Mandatory=$true)] [string]$Build,
    [Parameter(Mandatory=$true)] [string]$Runtime,
    [Parameter(Mandatory=$true)] [string]$Stage,
    [Parameter(Mandatory=$true)] [string]$PortAudioDll,
    [Parameter(Mandatory=$true)] [string]$QtLicenseDir
)
$ErrorActionPreference = 'Stop'
if (Test-Path $Stage) { throw "Use um diretório de preparação novo." }
function Checked([scriptblock]$Command) {
    & $Command
    if ($LASTEXITCODE -ne 0) { throw "Comando falhou com código $LASTEXITCODE" }
}
Checked { cmake --build $Build --config Release }
Checked { ctest --test-dir $Build -C Release --output-on-failure }
Checked { cmake --install $Build --config Release --prefix $Stage }
$Stage = (Resolve-Path $Stage).Path
Copy-Item "$Runtime/bin/*.dll" "$Stage/bin"
Copy-Item $PortAudioDll "$Stage/bin"
New-Item -ItemType Directory -Force "$Stage/share/licenses" | Out-Null
Copy-Item "$Runtime/share/licenses/*" "$Stage/share/licenses" -Recurse
Copy-Item $QtLicenseDir "$Stage/share/licenses/Qt" -Recurse
Copy-Item "$PSScriptRoot/../docs/licencas.md" "$Stage/share/licenses"
Checked { windeployqt --release --compiler-runtime "$Stage/bin/escutenus-live.exe" }
$Identity = Get-Content "$Build/identity.h" -Raw
$Version = [regex]::Match($Identity, 'LIVE_VERSION "([^"]+)"').Groups[1].Value
if (!$Version) { throw "Versão ausente no build." }
Get-ChildItem -Recurse -File $Stage | ForEach-Object {
    (Get-FileHash -Algorithm SHA256 $_.FullName).Hash + '  ' + $_.FullName.Substring($Stage.Length + 1)
} | Set-Content "$Stage/SHA256SUMS" -Encoding ASCII
Checked { ISCC "/DAppVersion=$Version" "/DStage=$Stage" "$PSScriptRoot/windows.iss" }
