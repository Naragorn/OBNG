#!/usr/bin/env bash
# Extract the pinned Khronos layer privately. No system configuration changes.
set -euo pipefail
cd "$(dirname "$0")/../.."
q="$PWD/build-engine/xr31"
test ! -L build-engine && test ! -L "$q" && test -d "$q" && test ! -e "$q/layers"
mkdir -p "$q/layers"
cd "$q/layers"
curl -fSsL --retry 2 --max-time 100 'https://steamdeck-packages.steamos.cloud/archlinux-mirror/extra-3.9/os/x86_64/vulkan-validation-layers-1.4.350.1-1-x86_64.pkg.tar.zst' -o validation.pkg
echo "717d3775f9cf5614d95da912215d59a20fc2d37886cbbb1056aa9af68d0e8315  validation.pkg"|sha256sum --check
bsdtar -xf validation.pkg usr/lib/libVkLayer_khronos_validation.so usr/share/vulkan/explicit_layer.d/VkLayer_khronos_validation.json
sed -i 's|"libVkLayer_khronos_validation.so"|"/home/layers/usr/lib/libVkLayer_khronos_validation.so"|' usr/share/vulkan/explicit_layer.d/*.json
