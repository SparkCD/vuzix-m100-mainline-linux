#!/usr/bin/env bash
# Build Linux 7.4 mainline kernel + Vuzix M100 DTB + boot.img inside WSL2 Debian
set -euo pipefail

WORKDIR="${HOME}/m100-linux-7.4"
WIN_SRC="/mnt/c/Users/74998/Desktop/智能眼镜/m100/mainline"
KERNEL_TAG="v7.4"

echo "=== [1/6] Installing ARM cross-compile dependencies (if missing) ==="
sudo apt-get update
sudo apt-get install -y \
  git build-essential bc bison flex libssl-dev libelf-dev \
  gcc-arm-linux-gnueabihf device-tree-compiler mkbootimg cpio gzip

echo "=== [2/6] Fetching Linux ${KERNEL_TAG} (shallow clone) ==="
mkdir -p "${WORKDIR}"
if [ ! -d "${WORKDIR}/linux" ]; then
  git clone --depth=1 --branch "${KERNEL_TAG}" \
    https://git.kernel.org/pub/scm/linux/kernel/git/torvalds/linux.git \
    "${WORKDIR}/linux"
fi

cd "${WORKDIR}/linux"

echo "=== [3/6] Installing Vuzix M100 DTS and Kopin panel driver ==="
cp "${WIN_SRC}/omap4-vuzix-m100.dts" arch/arm/boot/dts/ti/omap/omap4-vuzix-m100.dts
cp "${WIN_SRC}/panel-vuzix-m100.c" drivers/gpu/drm/panel/panel-vuzix-m100.c

# Register DTB in Makefile if not already present
if ! grep -q "omap4-vuzix-m100.dtb" arch/arm/boot/dts/ti/omap/Makefile; then
  sed -i '/omap4-panda-es.dtb/a\\tomap4-vuzix-m100.dtb \\' arch/arm/boot/dts/ti/omap/Makefile
fi

# Register panel driver in Kconfig & Makefile if not already present
if ! grep -q "DRM_PANEL_VUZIX_M100" drivers/gpu/drm/panel/Kconfig; then
  cat <<'EOF' >> drivers/gpu/drm/panel/Kconfig

config DRM_PANEL_VUZIX_M100
	tristate "Vuzix M100 Kopin WQVGA DPI+I2C panel"
	depends on OF && I2C
	select DRM_KMS_HELPER
	help
	  Say Y here to enable support for the Vuzix M100 smart glasses
	  432x244 Kopin WQVGA display controlled via I2C (d2l @ 0x37).
EOF
fi

if ! grep -q "panel-vuzix-m100.o" drivers/gpu/drm/panel/Makefile; then
  echo 'obj-$(CONFIG_DRM_PANEL_VUZIX_M100) += panel-vuzix-m100.o' >> drivers/gpu/drm/panel/Makefile
fi

echo "=== [4/6] Configuring kernel (omap2plus_defconfig + m100_fragment.config) ==="
export ARCH=arm
export CROSS_COMPILE=arm-linux-gnueabihf-
make omap2plus_defconfig
./scripts/kconfig/merge_config.sh -m .config "${WIN_SRC}/m100_fragment.config"
make olddefconfig

echo "=== [5/6] Compiling zImage and omap4-vuzix-m100.dtb ==="
make -j"$(nproc)" zImage ti/omap/omap4-vuzix-m100.dtb

echo "=== [6/6] Packaging Android boot.img (zImage + appended DTB) ==="
cat arch/arm/boot/zImage arch/arm/boot/dts/ti/omap/omap4-vuzix-m100.dtb > "${WORKDIR}/zImage-dtb"
# Minimal empty ramdisk placeholder for first boot / kernel bringup test
: | cpio -H newc -o | gzip > "${WORKDIR}/empty-ramdisk.cpio.gz"

mkbootimg \
  --kernel "${WORKDIR}/zImage-dtb" \
  --ramdisk "${WORKDIR}/empty-ramdisk.cpio.gz" \
  --base 0x80000000 \
  --kernel_offset 0x00008000 \
  --ramdisk_offset 0x01000000 \
  --tags_offset 0x00000100 \
  --pagesize 2048 \
  --cmdline "console=ttyS2,115200n8 earlycon" \
  -o "${WIN_SRC}/m100-linux-7.4-boot.img"

ls -lh "${WIN_SRC}/m100-linux-7.4-boot.img"
echo "Done! Test non-destructively from Windows PowerShell with:"
echo "  adb reboot bootloader"
echo "  fastboot boot C:\\Users\\74998\\Desktop\\智能眼镜\\m100\\mainline\\m100-linux-7.4-boot.img"
