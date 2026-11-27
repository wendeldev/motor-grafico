#!/usr/bin/env bash
# Gera um APK modelo "falso" com o aapt (só manifesto, ícone, um .so e assets), com os mesmos
# textos reserva do modelo real. Serve para testar o exportador sem o NDK.
# Uso: fake_template.sh <android.jar> <saida.apk>
set -euo pipefail
JAR="$1"; OUT="$2"
W="$(mktemp -d)"
mkdir -p "$W/res/mipmap-mdpi" "$W/assets/game" "$W/lib/arm64-v8a"
python3 - "$W/res/mipmap-mdpi/ic_launcher.png" <<'PY'
import sys, zlib, struct
def chunk(t, d): return struct.pack(">I", len(d)) + t + d + struct.pack(">I", zlib.crc32(t + d) & 0xffffffff)
raw = b"".join(b"\x00" + b"\x80\x40\x20\xff" * 4 for _ in range(4))
png = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", 4, 4, 8, 6, 0, 0, 0)) + chunk(b"IDAT", zlib.compress(raw)) + chunk(b"IEND", b"")
open(sys.argv[1], "wb").write(png)
PY
echo "exemplo" > "$W/assets/game/LEIA-ME.txt"
head -c 20000 /dev/urandom > "$W/lib/arm64-v8a/libmotorgrafico.so"
cat > "$W/AndroidManifest.xml" <<XML
<?xml version="1.0" encoding="utf-8"?>
<manifest xmlns:android="http://schemas.android.com/apk/res/android"
    package="com.motorgrafico.jogo.pzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzz"
    android:versionCode="1" android:versionName="0.0.0-modelo________">
    <uses-sdk android:minSdkVersion="23" android:targetSdkVersion="23" />
    <application android:label="MGJOGO_____________________________________________________"
        android:icon="@mipmap/ic_launcher">
        <activity android:name="com.motorgrafico.player.PlayerActivity" android:exported="true">
            <intent-filter>
                <action android:name="android.intent.action.MAIN" />
                <category android:name="android.intent.category.LAUNCHER" />
            </intent-filter>
        </activity>
    </application>
</manifest>
XML
"${AAPT:-aapt}" package -f -M "$W/AndroidManifest.xml" -S "$W/res" -A "$W/assets" -I "$JAR" -F "$OUT"
(cd "$W" && zip -q -0 "$OUT" lib/arm64-v8a/libmotorgrafico.so)
rm -rf "$W"
