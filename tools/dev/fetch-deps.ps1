# Fetches pinned third-party C++ dependencies into third_party/ (Windows PowerShell 5.1+ compatible).
$ErrorActionPreference = 'Stop'

$root = Split-Path (Split-Path $PSScriptRoot -Parent) -Parent
$thirdParty = Join-Path $root 'third_party'
New-Item -ItemType Directory -Force $thirdParty | Out-Null

function Invoke-GitChecked {
    param([string[]]$GitArgs)
    & git @GitArgs
    if ($LASTEXITCODE -ne 0) {
        throw "git $($GitArgs -join ' ') failed with exit code $LASTEXITCODE"
    }
}

# 1. Google material-color-utilities (Apache-2.0) — sparse checkout of /cpp/ and /LICENSE
$mcuDest = Join-Path $thirdParty 'material-color-utilities'
$mcuUrl = 'https://github.com/material-foundation/material-color-utilities.git'
$mcuCommit = '5b3618b16fdc3825e21d5679bafd144662088ea1'

$mcuHave = ''
if (Test-Path (Join-Path $mcuDest '.git')) {
    $mcuHave = (& git -C $mcuDest rev-parse HEAD 2>$null)
    if ($mcuHave) { $mcuHave = $mcuHave.Trim() }
}

if ($mcuHave -eq $mcuCommit) {
    Write-Output "material-color-utilities already at $mcuCommit"
} else {
    if (-not (Test-Path (Join-Path $mcuDest '.git'))) {
        New-Item -ItemType Directory -Force $mcuDest | Out-Null
        Invoke-GitChecked @('-C', $mcuDest, 'init', '-q')
        Invoke-GitChecked @('-C', $mcuDest, 'remote', 'add', 'origin', $mcuUrl)
    }
    Invoke-GitChecked @('-C', $mcuDest, 'sparse-checkout', 'set', '--no-cone', '/cpp/', '/LICENSE')
    Invoke-GitChecked @('-C', $mcuDest, 'fetch', '-q', '--depth', '1', '--filter=blob:none', 'origin', $mcuCommit)
    Invoke-GitChecked @('-C', $mcuDest, 'checkout', '-q', '--detach', $mcuCommit)
    $mcuHave = (& git -C $mcuDest rev-parse HEAD).Trim()
    if ($mcuHave -ne $mcuCommit) {
        throw "Unexpected material-color-utilities commit: $mcuHave"
    }
    Write-Output "Fetched material-color-utilities ($mcuCommit) -> $mcuDest"
}

# 2. Meta Yoga Flexbox engine (MIT) — pinned tag v3.2.1
$yogaDest = Join-Path $thirdParty 'yoga'
$yogaUrl = 'https://github.com/facebook/yoga.git'
$yogaTag = 'v3.2.1'

$yogaHave = ''
if (Test-Path (Join-Path $yogaDest '.git')) {
    $yogaHave = (& git -C $yogaDest describe --tags --exact-match 2>$null)
    if ($yogaHave) { $yogaHave = $yogaHave.Trim() }
}

if ($yogaHave -eq $yogaTag) {
    Write-Output "yoga already at $yogaTag"
} else {
    if (Test-Path $yogaDest) {
        Remove-Item -Recurse -Force $yogaDest
    }
    Invoke-GitChecked @('clone', '-q', '--depth', '1', '--branch', $yogaTag, $yogaUrl, $yogaDest)
    Write-Output "Fetched yoga ($yogaTag) -> $yogaDest"
}

# 3. Fonts used by the ii-style UI, pinned by commit and SHA-256:
#    Google Sans Flex (SIL OFL 1.1) and Material Symbols Rounded (Apache-2.0).
$fontsDest = Join-Path $thirdParty 'fonts'
New-Item -ItemType Directory -Force $fontsDest | Out-Null
$mdiCommit = '10ecc14790612ca8fd164e3f4ffe9c16fc50d5b7'
$gfCommit = '4662aa00aa3cbe69de11428b65ead922c2ab9683'
$fonts = @(
    @{ Name = 'MaterialSymbolsRounded.ttf'; Sha = '7E74E36533CCEE12C2B81E75BFCF3CCF123D3BB7E7E46D65D94445F23DB0C97C'
       Url = "https://raw.githubusercontent.com/google/material-design-icons/$mdiCommit/variablefont/MaterialSymbolsRounded%5BFILL,GRAD,opsz,wght%5D.ttf" },
    @{ Name = 'MaterialSymbols-LICENSE.txt'; Sha = '58D1E17FFE5109A7AE296CAAFCADFDBE6A7D176F0BC4AB01E12A689B0499D8BD'
       Url = "https://raw.githubusercontent.com/google/material-design-icons/$mdiCommit/LICENSE" },
    @{ Name = 'GoogleSansFlex.ttf'; Sha = 'A9AC770798857D5E8AC593CED42B22E40A7C08CEC98319F92B0ECCC2783A77BA'
       Url = "https://raw.githubusercontent.com/google/fonts/$gfCommit/ofl/googlesansflex/GoogleSansFlex%5BROND,opsz,slnt,wdth,wght%5D.ttf" },
    @{ Name = 'GoogleSansFlex-OFL.txt'; Sha = 'FC13D69F63E36D284B6E383D4D1463D8AD404F0AA065E57CF961252D51063137'
       Url = "https://raw.githubusercontent.com/google/fonts/$gfCommit/ofl/googlesansflex/OFL.txt" },
    # Curated crDroid & LMOSystemUIClock OFL/Apache-2.0 fonts from google/fonts
    @{ Name = 'Nunito.ttf'; Sha = 'BB55A5CA5C2042335B3991AF27C4D0705D0EF41CAC6164AC737FD8F2A1E85207'
       Url = 'https://raw.githubusercontent.com/google/fonts/main/ofl/nunito/Nunito%5Bwght%5D.ttf' },
    @{ Name = 'Rubik.ttf'; Sha = '1B3A7437BA2AF80E465E773ED60C5036D1BA6ACE492D89046DBCF18FB31E4E88'
       Url = 'https://raw.githubusercontent.com/google/fonts/main/ofl/rubik/Rubik%5Bwght%5D.ttf' },
    @{ Name = 'Comfortaa.ttf'; Sha = '0FC3F45DC48B614DB9C39181502544B37217ECBF8BEE2FB35886992BC96C5BD3'
       Url = 'https://raw.githubusercontent.com/google/fonts/main/ofl/comfortaa/Comfortaa%5Bwght%5D.ttf' },
    @{ Name = 'Exo2.ttf'; Sha = '205A448676A2586F9C57C25F3D5C58CA8DB7E6CF5EDF7506783A010C6FE2BFB5'
       Url = 'https://raw.githubusercontent.com/google/fonts/main/ofl/exo2/Exo2%5Bwght%5D.ttf' },
    @{ Name = 'Quicksand.ttf'; Sha = '39C9B64223561F56AAFF6062A6F04063C4FC86809AD6768722C06614D977E1CC'
       Url = 'https://raw.githubusercontent.com/google/fonts/main/ofl/quicksand/Quicksand%5Bwght%5D.ttf' },
    @{ Name = 'PlusJakartaSans.ttf'; Sha = '89B3FB38AA0D275D7A731D0D817A4F1622B316B4D7FBDEDCF02EE9099FF68BC8'
       Url = 'https://raw.githubusercontent.com/google/fonts/main/ofl/plusjakartasans/PlusJakartaSans%5Bwght%5D.ttf' },
    @{ Name = 'SpaceGrotesk.ttf'; Sha = 'ACAD6DE1FC93436F5C0F1F4137751EF04F1AEA3063E7036535970FFCFBD79F72'
       Url = 'https://raw.githubusercontent.com/google/fonts/main/ofl/spacegrotesk/SpaceGrotesk%5Bwght%5D.ttf' },
    @{ Name = 'JetBrainsMono.ttf'; Sha = '48715A42EC242C21E9F02692891E147D022299A52E48D5E413E1A942193FFEDA'
       Url = 'https://raw.githubusercontent.com/google/fonts/main/ofl/jetbrainsmono/JetBrainsMono%5Bwght%5D.ttf' },
    @{ Name = 'Poppins-Regular.ttf'; Sha = '7E65201E9B79159E2300267CC885E16C8DCEF2424CDFA09A29BFB0980A94A7BA'
       Url = 'https://raw.githubusercontent.com/google/fonts/main/ofl/poppins/Poppins-Regular.ttf' },
    @{ Name = 'Poppins-Medium.ttf'; Sha = '90373E7D838D32468438FC3E152DCA0BDB12EDCAB99EA639F158790B1BA1FD05'
       Url = 'https://raw.githubusercontent.com/google/fonts/main/ofl/poppins/Poppins-Medium.ttf' },
    @{ Name = 'Poppins-SemiBold.ttf'; Sha = 'D3BF1BDAF0550E83DA9AC0B1D1D9FE6DB086835A83AA28578E609A394B9A0286'
       Url = 'https://raw.githubusercontent.com/google/fonts/main/ofl/poppins/Poppins-SemiBold.ttf' },
    @{ Name = 'Poppins-Bold.ttf'; Sha = '983676516167748B74DE6F4771FB384C664FD913ACB8B471122ECACF5DA5EA6C'
       Url = 'https://raw.githubusercontent.com/google/fonts/main/ofl/poppins/Poppins-Bold.ttf' },
    @{ Name = 'AlbertSans.ttf'; Sha = '8FE5D4CF5822D7096D4D17AD781C90F97C745AC13A22BE619DB74966FBA45FDA'
       Url = 'https://raw.githubusercontent.com/google/fonts/main/ofl/albertsans/AlbertSans%5Bwght%5D.ttf' },
    @{ Name = 'Doto.ttf'; Sha = '6F4FE7D37853B91DF3698DAA84CDE2DBE1C9695D88C986E6510134910337D426'
       Url = 'https://raw.githubusercontent.com/google/fonts/main/ofl/doto/Doto%5BROND,wght%5D.ttf' },
    @{ Name = 'Audiowide.ttf'; Sha = 'C7C0F2B0F6FAD8C623E31772CE79F94A4EDB9321FFCE9FCE978EA892D20AE730'
       Url = 'https://raw.githubusercontent.com/google/fonts/main/ofl/audiowide/Audiowide-Regular.ttf' },
    @{ Name = 'CabinSketch-Bold.ttf'; Sha = '0961688037B97947495C2E35E6E5A93F2B234490514E33346605FFEDF9C7E6BE'
       Url = 'https://raw.githubusercontent.com/google/fonts/main/ofl/cabinsketch/CabinSketch-Bold.ttf' },
    @{ Name = 'SpecialElite.ttf'; Sha = 'A776FCB4CEB8BDF03E2967688EBDAD42680DE5B91A7E62C17E718AE212D14BC4'
       Url = 'https://raw.githubusercontent.com/google/fonts/main/apache/specialelite/SpecialElite-Regular.ttf' },
    @{ Name = 'PlayfairDisplay.ttf'; Sha = 'C40F2293766A503BC70CCE9E512EF844A4CCB7CBCDE792FE2EA31D191917D8D6'
       Url = 'https://raw.githubusercontent.com/google/fonts/main/ofl/playfairdisplay/PlayfairDisplay%5Bwght%5D.ttf' },
    @{ Name = 'Syne.ttf'; Sha = 'CE5AC77142A65CAB2248A1A2EBB740B1D4D9C20B52488877D3FF664D1356104A'
       Url = 'https://raw.githubusercontent.com/google/fonts/main/ofl/syne/Syne%5Bwght%5D.ttf' }
)
$ProgressPreference = 'SilentlyContinue'
foreach ($f in $fonts) {
    $out = Join-Path $fontsDest $f.Name
    if ((Test-Path $out) -and ((Get-FileHash $out -Algorithm SHA256).Hash -eq $f.Sha)) {
        Write-Output "$($f.Name) already present"
        continue
    }
    Invoke-WebRequest -UseBasicParsing $f.Url -OutFile $out
    $have = (Get-FileHash $out -Algorithm SHA256).Hash
    if ($have -ne $f.Sha) {
        Remove-Item $out -Force
        throw "Hash mismatch for $($f.Name): $have"
    }
    Write-Output "Fetched $($f.Name)"
}
