param(
    [Parameter(Mandatory)][string]$SdkRoot,
    [Parameter(Mandatory)][string]$JavaHome,
    [string]$OutputDirectory = 'out/android-parity-apk',
    [string]$SigningKey
)

$ErrorActionPreference='Stop'
$repo=(Resolve-Path (Join-Path $PSScriptRoot '..')).Path
$sdk=(Resolve-Path $SdkRoot).Path
$java=(Resolve-Path $JavaHome).Path
$tools=Join-Path $sdk 'build-tools/35.0.0'
$ndk=Join-Path $sdk 'ndk/27.2.12479018'
$ninja=Join-Path $sdk 'cmake/3.22.1/bin/ninja.exe'
$platform=Join-Path $sdk 'platforms/android-35/android.jar'
$aapt=Join-Path $tools 'aapt2.exe'
$zipalign=Join-Path $tools 'zipalign.exe'
$signer=Join-Path $tools 'apksigner.bat'
$keytool=Join-Path $java 'bin/keytool.exe'
$javac=Join-Path $java 'bin/javac.exe'
$d8=Join-Path $tools 'd8.bat'
foreach($dependency in @($platform,$aapt,$zipalign,$signer,$keytool,$javac,$d8,$ninja,(Join-Path $ndk 'build/cmake/android.toolchain.cmake'))) {
    if(!(Test-Path -LiteralPath $dependency)){throw "Missing Android toolchain file $dependency"}
}
$out=(New-Item -ItemType Directory -Force -Path $OutputDirectory).FullName
function Invoke-Checked([string]$Program,[string[]]$Arguments) {
    & $Program @Arguments
    if($LASTEXITCODE -ne 0){throw "$Program exited with code $LASTEXITCODE"}
}
$architectures=@('arm64-v8a','x86_64')
foreach($abi in $architectures) {
    $build=Join-Path $out $abi
    Invoke-Checked cmake @('-S',$repo,'-B',$build,'-G','Ninja',
        "-DCMAKE_MAKE_PROGRAM=$ninja","-DCMAKE_TOOLCHAIN_FILE=$ndk/build/cmake/android.toolchain.cmake",
        "-DANDROID_ABI=$abi",'-DANDROID_PLATFORM=android-26','-DANDROID_STL=c++_static',
        '-DBUILD_TESTING=OFF','-DCMAKE_BUILD_TYPE=Release')
    Invoke-Checked cmake @('--build',$build,'--parallel','4')
}
$unsigned=Join-Path $out 'unsigned.apk'
$aligned=Join-Path $out 'aligned.apk'
$signed=Join-Path $out 'DarkCraft-Android-Preview.apk'
Invoke-Checked $aapt @('link','-o',$unsigned,'-I',$platform,'--manifest',(Join-Path $repo 'android/AndroidManifest.xml'),
    '-A',(Join-Path $repo 'assets'),'-0','wav')
$javaOut=(New-Item -ItemType Directory -Force (Join-Path $out 'java')).FullName
$javaSources=@(Get-ChildItem -LiteralPath (Join-Path $repo 'android/src/com/coolbeangames/darkcraft') -Filter *.java | Select-Object -ExpandProperty FullName)
Invoke-Checked $javac (@('--release','8','-encoding','UTF-8','-cp',$platform,'-d',$javaOut)+$javaSources)
$javaClasses=@(Get-ChildItem -LiteralPath $javaOut -Recurse -Filter *.class | Select-Object -ExpandProperty FullName)
$previousJava=$env:JAVA_HOME
try {
    $env:JAVA_HOME=$java
    Invoke-Checked $d8 (@('--min-api','26','--lib',$platform,'--output',$javaOut)+$javaClasses)
} finally {$env:JAVA_HOME=$previousJava}
Add-Type -AssemblyName System.IO.Compression.FileSystem
$zip=[IO.Compression.ZipFile]::Open($unsigned,[IO.Compression.ZipArchiveMode]::Update)
try {
    [void][IO.Compression.ZipFileExtensions]::CreateEntryFromFile($zip,(Join-Path $javaOut 'classes.dex'),'classes.dex')
    foreach($abi in $architectures) {
        $library=Join-Path $out "$abi/libdarkcraft.so"
        [void][IO.Compression.ZipFileExtensions]::CreateEntryFromFile($zip,$library,"lib/$abi/libdarkcraft.so",
            [IO.Compression.CompressionLevel]::Optimal)
    }
} finally {$zip.Dispose()}
Invoke-Checked $zipalign @('-f','4',$unsigned,$aligned)
$key=if($SigningKey){(Resolve-Path $SigningKey).Path}else{Join-Path $out 'preview-signing.p12'}
if(!(Test-Path -LiteralPath $key)) {
    Invoke-Checked $keytool @('-genkeypair','-keystore',$key,'-storepass','android','-keypass','android',
        '-alias','darkcraft-preview','-keyalg','RSA','-keysize','2048','-validity','10000','-dname','CN=DarkCraft Preview')
}
$previousJava=$env:JAVA_HOME
try {
    $env:JAVA_HOME=$java
    Invoke-Checked $signer @('sign','--ks',$key,'--ks-pass','pass:android','--out',$signed,$aligned)
    Invoke-Checked $signer @('verify','--verbose',$signed)
} finally {$env:JAVA_HOME=$previousJava}
Write-Output $signed
