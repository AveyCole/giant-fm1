# Giant FM-1: builds GiantFM1.apk with the Android SDK's own tools (no Gradle).
# Needs: Android SDK (platform 35, build-tools 35.0.0, NDK, CMake 3.22.1) and JDK 17 for signing.
param([switch]$Preview, [switch]$Phone, [switch]$ReuseQuestCartridges, [string]$HubLibrary)   # -Preview: the scripted flat-screen version for the Android emulator (x86-64)
                                          # -Phone: the flat-screen version for an Android phone (arm64), touch to move
$ErrorActionPreference = 'Stop'
$Root  = $PSScriptRoot
$Sdk   = if ($env:ANDROID_HOME) { $env:ANDROID_HOME } else { "$env:LOCALAPPDATA\Android\Sdk" }
$Ndk   = Get-ChildItem "$Sdk\ndk" -Directory | Sort-Object Name -Descending | Select-Object -First 1 -ExpandProperty FullName
$Cmake = "$Sdk\cmake\3.22.1\bin"
$Bt    = "$Sdk\build-tools\35.0.0"
$Jar   = "$Sdk\platforms\android-35\android.jar"
$Jdk   = if ($env:JAVA_HOME) { $env:JAVA_HOME } else { "$env:LOCALAPPDATA\Android\jdk17" }
$Out   = if ($Phone -and $Preview) { "$env:TEMP\giantfm1-phone86" } elseif ($Phone) { "$env:TEMP\giantfm1-phone" } elseif ($Preview) { "$env:TEMP\giantfm1-preview" } else { "$env:TEMP\giantfm1-build" }   # (short: Windows paths have a length limit)
$Abi   = if ($Preview) { 'x86_64' } else { 'arm64-v8a' }
$Manifest = if ($Phone) { "$Root\AndroidManifest.phone.xml" } elseif ($Preview) { "$Root\AndroidManifest.preview.xml" } else { "$Root\AndroidManifest.xml" }
$Apk  = if ($Phone) { "$Root\GiantFM1-phone.apk" } elseif ($Preview) { "$Root\GiantFM1-preview.apk" } else { "$Root\GiantFM1.apk" }
$PreviewFlag = if ($Preview -or $Phone) { 'ON' } else { 'OFF' }
$PhoneFlag = if ($Phone) { 'ON' } else { 'OFF' }
if ($Phone) { $env:CART_SD = '/data/data/com.aveycole.giantfm1.phone/files' }   # (where the cartridges keep their saves)

New-Item -ItemType Directory -Force "$Out\cmake", "$Out\apk\lib\$Abi" | Out-Null

Write-Host '== native code'
& "$Cmake\cmake.exe" -S $Root -B "$Out\cmake" -G Ninja "-DCMAKE_MAKE_PROGRAM=$Cmake\ninja.exe" `
    "-DCMAKE_TOOLCHAIN_FILE=$Ndk\build\cmake\android.toolchain.cmake" "-DANDROID_ABI=$Abi" `
    -DANDROID_PLATFORM=android-29 -DCMAKE_BUILD_TYPE=Release "-DPREVIEW=$PreviewFlag" "-DPHONE=$PhoneFlag" | Out-Host
if ($LASTEXITCODE) { throw 'cmake configure failed' }
& "$Cmake\cmake.exe" --build "$Out\cmake" | Out-Host
if ($LASTEXITCODE) { throw 'native build failed' }

Copy-Item "$Out\cmake\libgiantfm1.so" "$Out\apk\lib\$Abi\" -Force
$Libs = @("lib/$Abi/libgiantfm1.so")
if (-not $Preview -and -not $Phone) { Copy-Item "$Root\third_party\openxr\lib\$Abi\libopenxr_loader.so" "$Out\apk\lib\$Abi\" -Force; $Libs += "lib/$Abi/libopenxr_loader.so" }
& "$Ndk\toolchains\llvm\prebuilt\windows-x86_64\bin\llvm-strip.exe" --strip-unneeded "$Out\apk\lib\$Abi\libgiantfm1.so"
if ($ReuseQuestCartridges) {
    if ($Phone -or $Preview) { throw 'Cartridge reuse needs a Quest build' }
    Add-Type -AssemblyName System.IO.Compression.FileSystem
    $archive = [IO.Compression.ZipFile]::OpenRead($Apk)
    try {
        $entries = @($archive.Entries | Where-Object { $_.FullName -match '^lib/arm64-v8a/libcart_[a-zA-Z0-9_]+\.so$' })
        if ($entries.Count -lt 40 -or $entries.Name -notcontains 'libcart_fwsc.so') { throw 'Incomplete cartridge set in existing APK' }
        foreach ($entry in $entries) {
            [IO.Compression.ZipFileExtensions]::ExtractToFile($entry, "$Out\apk\lib\$Abi\$($entry.Name)", $true)
            $Libs += $entry.FullName
        }
    } finally { $archive.Dispose() }
    if ($HubLibrary) {
        Copy-Item -LiteralPath $HubLibrary -Destination "$Out\apk\lib\$Abi\libcart_fwsc.so" -Force -ErrorAction Stop
        & "$Ndk\toolchains\llvm\prebuilt\windows-x86_64\bin\llvm-strip.exe" --strip-unneeded "$Out\apk\lib\$Abi\libcart_fwsc.so"
        if ($LASTEXITCODE) { throw 'Hub library strip failed' }
    }
} else {
    if ($Preview -and $env:GFM_PREVIEW_CARTS) {   # (the preview: x86_64 cartridges built beforehand, e.g. CART_CC=... cartridges/build.sh <dir>)
        foreach ($c in Get-ChildItem "$env:GFM_PREVIEW_CARTS\libcart_*.so") { Copy-Item $c.FullName "$Out\apk\lib\$Abi\" -Force; $Libs += "lib/$Abi/$($c.Name)" }
    }
    if (-not $Preview) {
        Write-Host '== firmware cartridges'
        $Bash = @("$env:ProgramFiles\Git\bin\bash.exe", 'C:\devkitPro\msys2\usr\bin\bash.exe') | Where-Object { Test-Path $_ } | Select-Object -First 1
        if (-not $Bash) { $Bash = (Get-Command bash -ErrorAction Stop).Source }
        & $Bash "$Root/cartridges/build.sh" ("$Out/carts" -replace '\\','/') | Out-Host
        if ($LASTEXITCODE) { throw 'cartridge build failed' }
        foreach ($c in Get-ChildItem "$Out\carts\libcart_*.so") {
            Copy-Item $c.FullName "$Out\apk\lib\$Abi\" -Force
            & "$Ndk\toolchains\llvm\prebuilt\windows-x86_64\bin\llvm-strip.exe" --strip-unneeded "$Out\apk\lib\$Abi\$($c.Name)"
            $Libs += "lib/$Abi/$($c.Name)"
        }
    }

    Write-Host '== the FM-1 emulator cartridge (fm1-emu, Rust): runs Firmware Hub packages (.fwsc) as they are'
    $Cargo = @("$env:USERPROFILE\scoop\persist\rustup\.cargo\bin\cargo.exe", "$env:USERPROFILE\.cargo\bin\cargo.exe") | Where-Object { Test-Path $_ } | Select-Object -First 1
    $RustTarget = if ($Preview) { 'x86_64-linux-android' } else { 'aarch64-linux-android' }
    Push-Location "$Root\cartridges\fwsc"
    $env:CARGO_TARGET_DIR = "$env:TEMP\giantfm1-fwsc"
    $eap = $ErrorActionPreference; $ErrorActionPreference = 'Continue'   # (cargo reports its progress on stderr)
    & $Cargo build --release --quiet --target $RustTarget 2>&1 | ForEach-Object { "$_" } | Out-Host
    $code = $LASTEXITCODE
    $ErrorActionPreference = $eap
    Pop-Location
    if ($code) { throw 'fm1-emu cartridge build failed' }
    Copy-Item "$env:TEMP\giantfm1-fwsc\$RustTarget\release\libcart_fwsc.so" "$Out\apk\lib\$Abi\" -Force
    & "$Ndk\toolchains\llvm\prebuilt\windows-x86_64\bin\llvm-strip.exe" --strip-unneeded "$Out\apk\lib\$Abi\libcart_fwsc.so"
    if ($Libs -notcontains "lib/$Abi/libcart_fwsc.so") { $Libs += "lib/$Abi/libcart_fwsc.so" }

}

Write-Host '== java (the web browser on the PC)'
$env:JAVA_HOME = $Jdk
$env:PATH = "$Jdk\bin;$env:PATH"
Remove-Item -Recurse -Force "$Out\java", "$Out\apk\classes.dex" -ErrorAction SilentlyContinue
New-Item -ItemType Directory -Force "$Out\java" | Out-Null
$JavaSrc = @(Get-ChildItem "$Root\java" -Recurse -Filter *.java | ForEach-Object FullName)
& "$Jdk\bin\javac.exe" --release 11 -nowarn -classpath $Jar -d "$Out\java" @JavaSrc
if ($LASTEXITCODE) { throw 'javac failed' }
$Classes = @(Get-ChildItem "$Out\java" -Recurse -Filter *.class | ForEach-Object FullName)
& "$Bt\d8.bat" --min-api 29 --lib $Jar --output "$Out\apk" @Classes
if ($LASTEXITCODE) { throw 'd8 failed' }
$Libs += 'classes.dex'

Write-Host '== package'
Remove-Item "$Out\unaligned.apk", "$Out\aligned.apk" -ErrorAction SilentlyContinue
& "$Bt\aapt2.exe" compile --dir "$Root\res" -o "$Out\icons.zip"
if ($LASTEXITCODE) { throw 'icon compilation failed' }
& "$Bt\aapt2.exe" link -o "$Out\unaligned.apk" --manifest $Manifest -I $Jar "$Out\icons.zip"
if ($LASTEXITCODE) { throw 'aapt2 link failed' }
Push-Location "$Out\apk"
& "$Bt\aapt.exe" add "$Out\unaligned.apk" @Libs | Out-Host
$code = $LASTEXITCODE
Pop-Location
if ($code) { throw 'aapt add failed' }
& "$Bt\zipalign.exe" -f -p 4 "$Out\unaligned.apk" "$Out\aligned.apk"
if ($LASTEXITCODE) { throw 'zipalign failed' }

Write-Host '== sign (the Android debug key)'
$Ks = "$env:USERPROFILE\.android\debug.keystore"
if (-not (Test-Path $Ks)) {
    & "$Jdk\bin\keytool.exe" -genkeypair -keystore $Ks -storepass android -keypass android -alias androiddebugkey `
        -keyalg RSA -keysize 2048 -validity 10000 -dname 'CN=Android Debug,O=Android,C=US'
}
$env:JAVA_HOME = $Jdk
$env:PATH = "$Jdk\bin;$env:PATH"
& "$Bt\apksigner.bat" sign --ks $Ks --ks-pass pass:android --key-pass pass:android --ks-key-alias androiddebugkey `
    --out $Apk "$Out\aligned.apk"
if ($LASTEXITCODE) { throw 'apksigner failed' }
& "$Bt\apksigner.bat" verify $Apk
if ($LASTEXITCODE) { throw 'apk verify failed' }
Write-Host "== done: $Apk"
