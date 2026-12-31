#!/bin/bash
# M8AX - Compila La APK Sin Gradle: NDK + aapt2 + d8 + apksigner
# Una Sola APK Para Todos Los Moviles: arm64, arm32, x86_64 Y x86, Android 8+
set -e
cd "$(dirname "$0")"
TC="$HOME/workspace/android-toolchain"
export JAVA_HOME="$TC/jdk"
export PATH="$JAVA_HOME/bin:$PATH"
SDK="$TC/sdk"
NDK="$SDK/ndk/26.3.11579264"
BT="$SDK/build-tools/34.0.0"
AJAR="$SDK/platforms/android-34/android.jar"
STRIP="$NDK/toolchains/llvm/prebuilt/linux-x86_64/bin/llvm-strip"
OUT=build
# Fecha fija de compilacion: 10/11/2026 00:00:00 hora de Madrid.
export SOURCE_DATE_EPOCH=$(TZ=Europe/Madrid date -d "2026-11-10 00:00:00" +%s)
export ZERO_AR_DATE=1
rm -rf "$OUT"
mkdir -p "$OUT/classes" "$OUT/apk/assets"

for ABI in arm64-v8a armeabi-v7a x86_64 x86; do
  echo "=== $ABI ==="
  mkdir -p "$OUT/native-$ABI" "$OUT/apk/lib/$ABI"
  cmake -S app/src/main/cpp -B "$OUT/native-$ABI" \
    -DCMAKE_TOOLCHAIN_FILE="$NDK/build/cmake/android.toolchain.cmake" \
    -DANDROID_ABI="$ABI" -DANDROID_PLATFORM=android-26 \
    -DCMAKE_BUILD_TYPE=Release > "$OUT/cmake-$ABI.log"
  cmake --build "$OUT/native-$ABI" -j4
  cp "$OUT/native-$ABI/libm8axminer.so" "$OUT/apk/lib/$ABI/"
  "$STRIP" --strip-unneeded "$OUT/apk/lib/$ABI/libm8axminer.so"
done
cp app/src/main/assets/* "$OUT/apk/assets/"

javac -source 8 -target 8 -classpath "$AJAR" -d "$OUT/classes" \
  $(find app/src/main/java -name '*.java')
"$BT/d8" --lib "$AJAR" --min-api 26 --output "$OUT/apk" $(find "$OUT/classes" -name '*.class')

"$BT/aapt2" compile --dir app/src/main/res -o "$OUT/res.zip"
"$BT/aapt2" link -o "$OUT/unsigned.apk" -I "$AJAR" "$OUT/res.zip" \
  --manifest app/src/main/AndroidManifest.xml \
  -A app/src/main/assets --min-sdk-version 26 --target-sdk-version 34 \
  --version-code 44 --version-name 10.03.77
cd "$OUT/apk"
touch -d "@$SOURCE_DATE_EPOCH" classes.dex $(find lib -type f)
zip -q -X -r ../unsigned.apk classes.dex lib
cd ../..
python3 - "$OUT/unsigned.apk" "$SOURCE_DATE_EPOCH" <<'PYEOF'
import sys, zipfile, shutil, time, os
src, epoch = sys.argv[1], int(sys.argv[2])
tmp = src + ".tmp"
fecha = (2026, 11, 10, 0, 0, 0)  # 10/11/2026 00:00:00 tal cual
with zipfile.ZipFile(src) as zin, zipfile.ZipFile(tmp, "w") as zout:
    for info in zin.infolist():
        data = zin.read(info.filename)
        ni = zipfile.ZipInfo(info.filename, fecha)
        ni.compress_type = info.compress_type
        ni.external_attr = info.external_attr
        ni.create_system = info.create_system
        zout.writestr(ni, data)
shutil.move(tmp, src)
PYEOF
"$BT/zipalign" -f 4 "$OUT/unsigned.apk" "$OUT/aligned.apk"
# La clave de firmar no va en el codigo: se pasa por entorno.
#   M8AX_KEYSTORE=/ruta/a/mi-clave.keystore M8AX_KS_PASS=... ./build.sh
: "${M8AX_KEYSTORE:?Falta M8AX_KEYSTORE con la ruta de mi clave}"
: "${M8AX_KS_PASS:?Falta M8AX_KS_PASS con la contrasena de mi clave}"
"$BT/apksigner" sign --ks "$M8AX_KEYSTORE" --ks-pass "pass:$M8AX_KS_PASS" \
  --key-pass "pass:$M8AX_KS_PASS" --out "$OUT/M8AX-NerdMiner-Android.apk" "$OUT/aligned.apk"
"$BT/apksigner" verify --verbose "$OUT/M8AX-NerdMiner-Android.apk"
"$BT/aapt2" dump badging "$OUT/M8AX-NerdMiner-Android.apk" | head -n 5
mkdir -p "$HOME/workspace/your_files"
cp "$OUT/M8AX-NerdMiner-Android.apk" "$HOME/workspace/your_files/"
ls -lh "$HOME/workspace/your_files/M8AX-NerdMiner-Android.apk"
unzip -l "$HOME/workspace/your_files/M8AX-NerdMiner-Android.apk" | grep -E "lib/.*\.so|classes.dex"