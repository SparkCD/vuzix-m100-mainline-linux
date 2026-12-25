# Vuzix M100 — Mainline Linux 7.4 + Debian 13 Port

**English** | [简体中文](README.zh-CN.md)

Mainline **Linux 7.4.0** device tree, Kopin WQVGA (432×244) display driver, kernel configuration fragment, helper scripts, and prebuilt boot image for the **Vuzix M100 Smart Glasses** (TI OMAP4460 ES1.1, 1 GB RAM, 4 GB eMMC).

> **Decoupled GSI-style Architecture**: Mainline Linux 7.4 (LZMA `zImage` + DTB + embedded BusyBox initramfs) lives in the 8 MB `boot` partition (`/dev/mmcblk1p9`), while a native `armhf` **Debian GNU/Linux 13 (Trixie)** rootfs runs directly on `/dev/mmcblk1p13` (2.15 GB `userdata`), `/home` on `/dev/mmcblk1p11` (991 MB `system`), and `swap` on `/dev/mmcblk1p12` (512 MB `cache`). Future kernel upgrades (7.5+) only require rebuilding and flashing `boot`.

---

## Hardware Support Status (Verified on Real Hardware)

| Subsystem | Chip / Bus | Driver / Interface | Status |
| --- | --- | --- | --- |
| **SoC & RAM** | TI OMAP4460 ES1.1 Dual Cortex-A9, 1 GB RAM | `omap4460.dtsi` (992 MiB usable) | Working |
| **Storage** | 4 GB eMMC (`mmc2` 8-bit) + MicroSD (`mmc1`) | `/dev/mmcblk1`, `/dev/mmcblk0` | Working |
| **Display** | Kopin WQVGA 432×244 (`i2c-3 @ 0x37`, DPI 16-bit, `gpio-41` reset) | Custom `drivers/panel-vuzix-m100.c` + `omapdrm` + `/dev/fb0` (auto-backlight) | Working |
| **9-Axis IMU** | InvenSense MPU-9150 (`i2c-4 @ 0x68` + AK8975 `@ 0x0c` via `i2c-gate`) | `inv-mpu6050` + `ak8975` (`iio:device1`, `iio:device2`) | Working |
| **ALS / Proximity** | Avago APDS-9960 (`i2c-4 @ 0x39`, IRQ `gpio-13`) | `apds9960` (`iio:device0`) | Working |
| **Temperature** | TI TMP102 (`i2c-4 @ 0x48`) + OMAP4 Bandgap | `tmp102` (`hwmon0`), `cpu_thermal` (`hwmon1`) | Working |
| **Wi-Fi** | TI WiLink WL1283 (`mmc5`, IRQ `gpio-88`, EN `gpio-183`) | `wlcore` / `wl12xx` (`wlan0`, requires `wl128x-fw-5-*.bin` + `wl128x-nvs.bin`) | Working |
| **Bluetooth** | TI WiLink (`uart2`, EN `gpio-91`) | `hci_ll` (`hci0`, requires `TIInit_10.6.15.bts`) | Working |
| **Audio** | TI TLV320AIC3256 (`i2c-1 @ 0x18`, `mcbsp3`) | `tlv320aic32x4` + `simple-audio-card` (`Vuzix M100 Sound`) | Working |
| **Power & Charging** | TI TWL6032 (`i2c-1 @ 0x48`) + LTC4088 | `twl6030_usb` + `twl6030_gpadc` + `generic-adc-battery` (`/sys/class/power_supply/adc-battery/capacity`) | Working |
| **LED & Buttons** | Front camera white LED (`gpio-95`), 3 side buttons (`gpio-63/16/64`), power key | `/sys/class/leds/m100:white:camera`, `gpio-keys`, `twl4030_pwrbutton` | Working |
| **Camera & Autofocus** | OmniVision OV5650 (`i2c-2 @ 0x36`, 1-lane CSI2A `lanes=<3 1 0>`, `auxclk1_ck` 19.2 MHz, `gpio-83`/`gpio-34`) + ROHM BH6472 VCM (`i2c-2 @ 0x0c`) | Forward-ported `omap4iss` + custom `drivers/ov5650.c` + `drivers/bh6472.c` (`/dev/media0`, `/dev/video0`, `/dev/v4l-subdev5..6`, 1300×976 SBGGR10 RAW10, zero Ducati firmware) | Working |
| **USB Networking** | OMAP4 MUSB OTG (`configfs` RNDIS) | `usb0` (`192.168.7.2/24`, Telnet/SSH) | Working |

### Not Supported in Mainline Linux 7.4
- **PowerVR SGX540 GPU / Ducati IVAHD**: Closed-source proprietary blobs.
- **WiLink Legacy GPS**: Relies on obsolete TI proprietary `ti-st` + `gps_drv.ko`.

---

## Repository Layout

```text
vuzix-m100-mainline-linux/
├── dts/omap4-vuzix-m100.dts        # Mainline Linux 7.4 Device Tree (with ISS + OV5650)
├── drivers/panel-vuzix-m100.c      # Kopin WQVGA 432x244 DPI panel driver (68-reg I2C init + backlight)
├── drivers/ov5650.c                # OmniVision OV5650 1-lane MIPI CSI-2 camera driver (1300x976 RAW10)
├── drivers/bh6472.c                # ROHM BH6472 10-bit VCM autofocus lens driver
├── patches/                        # Mainline Linux 7.4 kernel patches (omap4iss, generic-adc-battery)
├── config/m100_fragment.config     # Kernel Kconfig fragment
├── scripts/                        # Build, on-device init/status, and V4L2 camera capture tool
├── prebuilt/m100-linux-7.4-boot.img # Ready-to-boot Android boot.img (7.31 MiB, LZMA + BusyBox initramfs)
└── LICENSE                         # GPL-2.0-only
```

---

## Quick Start (Non-Destructive Test via Fastboot)

> **Safety Warning**: Always back up your stock partitions first. **NEVER** overwrite `xloader`, `bootloader`, `device`, `efs`, or `mmcblk0boot0/1`.

1. Boot the M100 into Fastboot mode (`adb reboot bootloader`).
2. Test temporarily in RAM without touching eMMC:
   ```bash
   fastboot boot prebuilt/m100-linux-7.4-boot.img
   ```
3. The 432×244 display will light up with Linux console output, and a USB RNDIS network adapter will appear on the host.
4. Assign `192.168.7.1/24` to the host RNDIS interface and connect to `192.168.7.2`:
   - In rescue initramfs mode: `telnet 192.168.7.2`
   - Once Debian 13 rootfs is installed on `/dev/mmcblk1p13`: `ssh root@192.168.7.2`

To flash permanently to the `boot` partition:
```bash
fastboot flash boot prebuilt/m100-linux-7.4-boot.img
fastboot reboot
```

---

## Building from Mainline Linux 7.4 Source

1. Clone mainline Linux 7.4 (`git clone --depth 1 --branch v7.4 https://git.kernel.org/pub/scm/linux/kernel/git/torvalds/linux.git`).
2. Apply the kernel patch series from `patches/`:
   ```bash
   git apply /path/to/vuzix-m100-mainline-linux/patches/*.patch
   ```
3. Copy board files into the kernel tree:
   - `dts/omap4-vuzix-m100.dts` -> `arch/arm/boot/dts/ti/omap/` (and add `omap4-vuzix-m100.dtb` to `Makefile`)
   - `drivers/panel-vuzix-m100.c` -> `drivers/gpu/drm/panel/` (and wire `CONFIG_DRM_PANEL_VUZIX_M100` in `Kconfig` & `Makefile`)
   - `drivers/ov5650.c` & `drivers/bh6472.c` -> `drivers/media/i2c/` (wire `CONFIG_VIDEO_OV5650` and `CONFIG_VIDEO_BH6472` in `Kconfig` & `Makefile`)
4. Merge `config/m100_fragment.config` on top of `omap2plus_defconfig` (keep `CONFIG_KERNEL_LZMA=y` and `CONFIG_OMAP_IOMMU=n` to stay under the 8 MiB `boot` limit and avoid the OMAP4 IOMMU idle fault).
5. Cross-compile with `ARCH=arm CROSS_COMPILE=arm-linux-gnueabihf-`:
   ```bash
   make ARCH=arm CROSS_COMPILE=arm-linux-gnueabihf- -j$(nproc) zImage ti/omap/omap4-vuzix-m100.dtb
   cat arch/arm/boot/zImage arch/arm/boot/dts/ti/omap/omap4-vuzix-m100.dtb > zImage-dtb
   ```
6. Pack into an Android v0 `boot.img` (`base 0x80000000`, `kernel 0x80008000`, `ramdisk 0x81000000`, `tags 0x80000100`, `pagesize 2048`).

---

## Key Bringup Notes

- **Embedded initramfs**: Because the uncompressed kernel Image can overwrite an external ramdisk at `0x81000000`, the BusyBox initramfs is embedded directly via `CONFIG_INITRAMFS_SOURCE` and compressed with LZMA (`CONFIG_KERNEL_LZMA=y`).
- **Kopin Panel**: Requires `reset-gpios = <&gpio2 9 GPIO_ACTIVE_HIGH>` (`gpio-41`), `&dsi2` enabled for DPI clock/routing, and the 68-register I2C sequence + backlight enable registers (`0x12=0x00, 0x13=0x00, 0x1f=0x0f, 0x1d=0xff`).
- **OMAP4 IOMMU**: Disable `CONFIG_OMAP_IOMMU` to prevent a 33-second idle `iommu_fault_handler` crash.
- **Wi-Fi Firmware**: Mainline `wl12xx` expects `wl128x-fw-5-*.bin` (from Debian `firmware-ti-connectivity`) and `wl128x-nvs.bin` in `/lib/firmware/ti-connectivity/`, followed by an SDIO rebind after `switch_root`.

## License

GPL-2.0-only (matching the Linux kernel).
