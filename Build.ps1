param(
    [ValidateSet('primary','experimental')][string]$Variant = 'primary',
    [string]$Python = 'python',
    [switch]$RunTests,
    [string]$ReferenceOG,
    [string]$Reference221,
    [string]$ReferenceAE,
    [string]$AddressLibrary,
    [string]$FixtureDirectory
)
# The xmake rule disables automatic installation. Also mask install destinations.
$mods=$env:XSE_FO4_MODS_PATH
$game=$env:XSE_FO4_GAME_PATH
$ErrorActionPreference = 'Stop'
Push-Location -LiteralPath $PSScriptRoot
try {
    $env:XSE_FO4_MODS_PATH=$null
    $env:XSE_FO4_GAME_PATH=$null
    & $Python scripts/check_pins.py
    if ($LASTEXITCODE) { throw 'Unverified dependency checkout' }
    $experimental = if ($Variant -eq 'experimental') { 'y' } else { 'n' }
    & xmake f -m release "--experimental=$experimental" -y
    if ($LASTEXITCODE) { throw 'xmake configuration failed' }
    & xmake build HighPolyDismembermentFix
    if ($LASTEXITCODE) { throw 'DLL build failed' }
    $out = 'build/windows/x64/release'
    New-Item -ItemType Directory -Force -Path "build/$Variant",'validation' | Out-Null
    Copy-Item -LiteralPath "$out/HighPolyDismembermentFix.dll" -Destination "build/$Variant/" -Force
    Copy-Item -LiteralPath "$out/HighPolyDismembermentFix.pdb" -Destination "build/$Variant/" -Force -ErrorAction SilentlyContinue
    $verify = @('scripts/verify_dll.py',"build/$Variant/HighPolyDismembermentFix.dll",'--output',"validation/$Variant-dll.json")
    if ($Variant -eq 'experimental') { $verify += '--experimental' }
    & $Python @verify
    if ($LASTEXITCODE) { throw 'DLL validation failed' }

    if ($RunTests) {
        & xmake build CoreTests
        if ($LASTEXITCODE) { throw 'Core test build failed' }
        & "./$out/CoreTests.exe"
        if ($LASTEXITCODE) { throw 'Core tests failed' }

        if (-not $ReferenceOG -or -not $Reference221 -or -not $ReferenceAE -or -not $AddressLibrary) {
            throw 'Provide OG decoded image, AE 221 and 240 EXEs and their Address Library folder'
        }
        function Find-AddressBin([string]$version) {
            foreach ($prefix in @('', 'Address Library - ')){
                $file=Join-Path $AddressLibrary "${prefix}version-$version-0.bin"
                if(Test-Path -LiteralPath $file){return $file}
            }
            throw "Missing Address Library for $version"
        }
        & $Python scripts/verify_profiles.py --reference240 $ReferenceAE --reference221 $Reference221
        if ($LASTEXITCODE) { throw 'AE reference hashes failed' }
        & xmake build SiteTests
        if ($LASTEXITCODE) { throw 'Site test build failed' }
        & "./$out/SiteTests.exe" 163 $ReferenceOG (Find-AddressBin '1-10-163') 221 $Reference221 (Find-AddressBin '1-11-221') 240 $ReferenceAE (Find-AddressBin '1-11-240')
        if ($LASTEXITCODE) { throw 'Site tests failed' }

        & xmake build ProductionHarness
        if ($LASTEXITCODE) { throw 'Harness build failed' }
        & "./$out/ProductionHarness.exe" $ReferenceAE $Reference221 $ReferenceOG
        if ($LASTEXITCODE) { throw 'Harness failed' }
        if (-not $FixtureDirectory) { throw 'Provide private replay fixtures to run the complete GPU regression suite' }
        New-Item -ItemType Directory -Force -Path validation/shader | Out-Null
        foreach ($fixture in @('native.dxbc','indices.bin','vertices.bin','arm-constants.bin','thigh-constants.bin','right-thigh-constants.bin')) {
            Copy-Item -LiteralPath (Join-Path $FixtureDirectory $fixture) -Destination (Join-Path 'validation/shader' $fixture) -Force
        }
        & xmake build CorrectionTests
        if ($LASTEXITCODE) { throw 'Correction test build failed' }
        & "./$out/CorrectionTests.exe"
        if ($LASTEXITCODE) { throw 'Correction tests failed' }
        if ($Variant -eq 'experimental') {
            & xmake build ShaderIdentityTests
            if ($LASTEXITCODE) { throw 'Shader identity test build failed' }
            & "./$out/ShaderIdentityTests.exe"
            if ($LASTEXITCODE) { throw 'Shader identity tests failed' }
        }
    }
} finally { $env:XSE_FO4_MODS_PATH=$mods; $env:XSE_FO4_GAME_PATH=$game; Pop-Location }
