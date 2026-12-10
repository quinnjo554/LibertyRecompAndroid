#!/bin/bash
# Host shader tools the gta4-native override cache needs at build time.
#   - DXC: the copy bundled in tools/XenosRecomp (1.8.2407) crashes on the
#     Bink pixel shaders, so a newer official release is used.
#   - glslangValidator: GLSL overrides (motion blur).
#   - spirv-val ships with the NDK and needs no download.
# Everything lands in out/host-tools inside the repository.
set -euo pipefail
. "$(dirname "$0")/env.sh"
DEST="$REPO/out/host-tools"
DXC_URL="https://github.com/microsoft/DirectXShaderCompiler/releases/download/v1.9.2609/dxc_2026_09_29.zip"
GLSLANG_URL="https://github.com/KhronosGroup/glslang/releases/download/16.6.0/glslang-16.6.0-windows-x86_64-release.zip"
DXC_LINUX_URL="https://github.com/microsoft/DirectXShaderCompiler/releases/download/v1.9.2609/linux_dxc_2026_09_28.x86_x64.tar.gz"
mkdir -p "$DEST"
cd "$DEST"

# Linux: the bundled dxc-linux runs against this newer libdxcompiler.so
# (GTA4_NATIVE_DXC_LIBRARY_PATH); glslangValidator and spirv-val come from PATH.
if [ "$(uname -s)" = Linux ]; then
  if [ ! -f dxc-linux/lib/libdxcompiler.so ]; then
    curl -fsSL -o dxc-linux.tar.gz "$DXC_LINUX_URL"
    mkdir -p dxc-linux
    tar -xzf dxc-linux.tar.gz -C dxc-linux
  fi
  dxc-linux/bin/dxc --version
  exit 0
fi

if [ ! -x dxc/bin/x64/dxc.exe ]; then
  curl -fsSL -o dxc.zip "$DXC_URL"
  # The archive uses backslash separators, which unzip mangles.
  powershell -NoProfile -Command "Expand-Archive -Force dxc.zip dxc"
fi
if [ ! -x glslang/bin/glslangValidator.exe ]; then
  curl -fsSL -o glslang.zip "$GLSLANG_URL"
  unzip -q -o glslang.zip -d glslang
  cp glslang/bin/glslang.exe glslang/bin/glslangValidator.exe
fi
dxc/bin/x64/dxc.exe --version
glslang/bin/glslangValidator.exe --version | head -1
