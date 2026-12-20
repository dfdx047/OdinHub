#!/usr/bin/env bash
# Publica uma versão do Odin Hub no GitHub a partir DESTE computador:
#   1. lê a versão (versionName) do app/build.gradle.kts
#   2. tira as notas dessa versão do CHANGELOG.md (EN / PT-BR / ES)
#   3. corre os testes e compila o APK de release (assinado com a chave deste computador)
#   4. empacota o driver wrapper Adrenotools (ZeroFG v1.3 + FSR1 RCAS) + manifesto Vulkan Layer
#   5. salva os artefatos em APK/versao-jogavel/, cria a tag, envia tudo e publica a release
#
# Uso (na raiz do projeto):   ./scripts/release.sh
# Precisa do GitHub CLI com sessão iniciada:   sudo pacman -S github-cli && gh auth login
set -euo pipefail
cd "$(dirname "$0")/.."

die() { echo "✖ $*" >&2; exit 1; }

command -v gh >/dev/null || die "GitHub CLI não encontrado. Instale com: sudo pacman -S github-cli && gh auth login"
gh auth status >/dev/null 2>&1 || die "GitHub CLI sem sessão. Corra: gh auth login"

VERSION=$(grep -E 'versionName *= *"' app/build.gradle.kts | head -n1 | sed -E 's/.*"([^"]+)".*/\1/')
[ -n "$VERSION" ] || die "Não encontrei o versionName em app/build.gradle.kts"
TAG="v$VERSION"

[ -z "$(git status --porcelain)" ] || die "Há alterações por comitar. Faça commit primeiro."
git rev-parse "$TAG" >/dev/null 2>&1 && die "A tag $TAG já existe. Suba o versionName/versionCode."

mkdir -p build/release APK/versao-jogavel

# Notas: tudo entre "## vX.Y" e o próximo "## v" no CHANGELOG.md.
NOTES="build/release/notes-$TAG.md"
awk -v tag="$TAG" '
  $0 ~ "^## " tag "([ (—-].*)?$" { on = 1; next }
  on && /^## v/ { exit }
  on { print }
' CHANGELOG.md > "$NOTES"
[ -s "$NOTES" ] || die "Não há secção \"## $TAG\" no CHANGELOG.md."

echo "▶ Odin Hub $TAG — testes e APK de release…"
./gradlew --quiet testDebugUnitTest assembleRelease

APK_SRC=app/build/outputs/apk/release/app-release.apk
[ -f "$APK_SRC" ] || die "APK não encontrado em $APK_SRC (está assinado? veja o README, secção Signing)."
APK="build/release/OdinHub-$TAG.apk"
cp "$APK_SRC" "$APK"
cp "$APK_SRC" "APK/versao-jogavel/OdinHub-$TAG.apk"

# Empacota o driver Adrenotools (libvulkan_odinhub.so extraída do APK release + meta.json)
# e o manifesto da camada Vulkan (VK_LAYER_ODIN_graphics.json) para anexar na release.
DRIVER_ZIP="build/release/OdinHub-$TAG-ZeroFG-FSR-Driver.zip"
LAYER_JSON="build/release/VK_LAYER_ODIN_graphics.json"
python3 - "$APK" "$DRIVER_ZIP" "$LAYER_JSON" "$TAG" <<'PY'
import sys, zipfile

apk_path, zip_path, json_path, tag = sys.argv[1:5]
with zipfile.ZipFile(apk_path, "r") as apk:
    lib_bytes = apk.read("lib/arm64-v8a/libvulkan_odinhub.so")

meta_json = f"""{{
  "schemaVersion": 1,
  "name": "OdinHub ZeroFG v1.3 + FSR1 RCAS ({tag})",
  "description": "Wraps Adreno/Turnip with ZeroFG v1.3 Frame Generation (2x/3x/4x) and AMD FidelityFX FSR1 RCAS compute sharpening. Controlled live from Odin Hub.",
  "author": "Odin Hub (ZeroFG Apache-2.0 + AMD FSR1 MIT)",
  "packageVersion": "1",
  "vendor": "OdinHub",
  "driverVersion": "ZeroFG-1.3.0-{tag}",
  "minApi": 33,
  "libraryName": "libvulkan_odinhub.so"
}}
"""

layer_json = """{
  "file_format_version": "1.0.0",
  "layer": {
    "name": "VK_LAYER_ODIN_graphics",
    "type": "GLOBAL",
    "library_path": "libVkLayer_odinhub.so",
    "api_version": "1.3.275",
    "implementation_version": "1",
    "description": "Odin Hub Vulkan Layer (ZeroFG v1.3 + FSR1 RCAS)",
    "enable_environment": { "ENABLE_ODINHUB_GFX": "1" },
    "disable_environment": { "DISABLE_ODINHUB_GFX": "1" }
  }
}
"""

with zipfile.ZipFile(zip_path, "w", compression=zipfile.ZIP_DEFLATED) as out:
    out.writestr("meta.json", meta_json)
    out.writestr("libvulkan_odinhub.so", lib_bytes)

with open(json_path, "w", encoding="utf-8") as f:
    f.write(layer_json)
PY

cp "$DRIVER_ZIP" "APK/versao-jogavel/OdinHub-$TAG-ZeroFG-FSR-Driver.zip"
cp "$LAYER_JSON" "APK/versao-jogavel/VK_LAYER_ODIN_graphics.json"

echo "▶ Tag $TAG e envio para o GitHub…"
git tag -a "$TAG" -m "Odin Hub $TAG"
git push origin HEAD
git push origin "$TAG"

echo "▶ A publicar a release com APK + Driver Adrenotools + Manifesto Vulkan Layer…"
gh release create "$TAG" "$APK" "$DRIVER_ZIP" "$LAYER_JSON" --title "Odin Hub $TAG" --notes-file "$NOTES" --latest
rm -f "$NOTES"
echo "✔ Publicada: $(gh release view "$TAG" --json url -q .url)"
