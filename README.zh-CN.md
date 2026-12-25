# Vuzix M100 — 主线 Linux 7.4 + Debian 13 完整适配项目

[English](README.md) | **简体中文**

本项目为经典智能眼镜 **Vuzix M100**（TI OMAP4460 ES1.1，1 GB RAM，4 GB eMMC）提供完整的 **主线 Linux 7.4.0** 设备树、Kopin WQVGA（432×244）微显示屏驱动、内核配置片段、辅助脚本以及开箱即用的预编译引导镜像。

> **GSI 风格解耦架构**：主线 Linux 7.4 内核（LZMA 压缩 `zImage` + DTB + 内嵌 BusyBox initramfs）独立存放在 8 MB 的 `boot` 分区（`/dev/mmcblk1p9`），原生 `armhf` **Debian GNU/Linux 13 (Trixie)** 根文件系统运行在 `/dev/mmcblk1p13`（2.15 GB `userdata`），`/home` 挂载在 `/dev/mmcblk1p11`（991 MB `system`），`swap` 位于 `/dev/mmcblk1p12`（512 MB `cache`）。日后主线升级到 7.5+ 时，只需单独编译内核刷入 `boot` 分区，无需重装 Debian。

---

## 硬件适配状态（全部已实机验证）

| 模块 | 芯片 / 接口 | 驱动 / 节点 | 状态 |
| --- | --- | --- | --- |
| **SoC 与内存** | TI OMAP4460 ES1.1 双核 Cortex-A9，1 GB RAM | `omap4460.dtsi`（可用 992 MiB） | 已通 |
| **存储** | 4 GB eMMC (`mmc2` 8-bit) + MicroSD (`mmc1`) | `/dev/mmcblk1`、`/dev/mmcblk0` | 已通 |
| **微显示屏** | Kopin WQVGA 432×244（`i2c-3 @ 0x37`，16-bit DPI，`gpio-41` 复位） | 自研 `drivers/panel-vuzix-m100.c` + `omapdrm` + `/dev/fb0`（自动亮背光） | 已通 |
| **完整 9 轴 IMU** | InvenSense MPU-9150（`i2c-4 @ 0x68` + `i2c-gate` 下挂 AK8975 `@ 0x0c`） | `inv-mpu6050` + `ak8975`（`iio:device1`、`iio:device2`） | 已通 |
| **光感 / 距离** | Avago APDS-9960（`i2c-4 @ 0x39`，IRQ `gpio-13`） | `apds9960`（`iio:device0`） | 已通 |
| **温度传感器** | TI TMP102（`i2c-4 @ 0x48`）+ OMAP4 Bandgap | `tmp102`（`hwmon0`）、`cpu_thermal`（`hwmon1`） | 已通 |
| **Wi-Fi** | TI WiLink WL1283（`mmc5`，IRQ `gpio-88`，EN `gpio-183`） | `wlcore` / `wl12xx`（`wlan0`，需配合 `wl128x-fw-5-*.bin` + `wl128x-nvs.bin`） | 已通 |
| **蓝牙** | TI WiLink（`uart2`，EN `gpio-91`） | `hci_ll`（`hci0`，需 `TIInit_10.6.15.bts`） | 已通 |
| **音频** | TI TLV320AIC3256（`i2c-1 @ 0x18`，`mcbsp3`） | `tlv320aic32x4` + `simple-audio-card`（`Vuzix M100 Sound`） | 已通 |
| **电源与充电** | TI TWL6032（`i2c-1 @ 0x48`）+ LTC4088 | `twl6030_usb` + `twl6030_gpadc` + `generic-adc-battery`（`/sys/class/power_supply/adc-battery/capacity` 电量百分比） | 已通 |
| **指示灯与按键** | 前置白色提示灯（`gpio-95`）、3 颗侧键（`gpio-63/16/64`）、电源键 | `/sys/class/leds/m100:white:camera`、`gpio-keys`、`twl4030_pwrbutton` | 已通 |
| **摄像头与自动对焦** | OmniVision OV5650（`i2c-2 @ 0x36`，1-lane CSI2A `lanes=<3 1 0>`，`auxclk1_ck` 19.2 MHz，`gpio-83`/`gpio-34`）+ ROHM BH6472 VCM（`i2c-2 @ 0x0c`） | 前向移植 `omap4iss` + 自研 `drivers/ov5650.c` + `drivers/bh6472.c`（`/dev/media0`、`/dev/video0`、`/dev/v4l-subdev5..6`，1300×976 SBGGR10 RAW10，**零闭源 Ducati 固件**） | 已通 |
| **USB 网卡** | OMAP4 MUSB OTG（`configfs` RNDIS） | `usb0`（`192.168.7.2/24`，支持 Telnet/SSH） | 已通 |

### 主线 Linux 7.4 不支持的硬件（OMAP4460 平台固有限制）
- **PowerVR SGX540 3D GPU / Ducati 视频硬解**：闭源专有二进制驱动，无法适配现代主线内核。
- **WiLink 内置 GPS**：依赖老旧 TI 私有 `ti-st` + `gps_drv.ko`。

---

## 仓库目录结构

```text
vuzix-m100-mainline-linux/
├── dts/omap4-vuzix-m100.dts         # 主线 Linux 7.4 设备树源码（含 ISS + OV5650）
├── drivers/panel-vuzix-m100.c       # Kopin WQVGA 432x244 DPI 面板驱动（含 68 寄存器初始化与背光）
├── drivers/ov5650.c                 # OmniVision OV5650 1-lane MIPI CSI-2 摄像头驱动（1300x976 RAW10）
├── drivers/bh6472.c                 # ROHM BH6472 10-bit VCM 自动对焦马达驱动
├── patches/                         # 主线 Linux 7.4 内核补丁集（omap4iss、generic-adc-battery）
├── config/m100_fragment.config      # 内核配置片段
├── scripts/                         # WSL 构建脚本、板端工具脚本与 V4L2 拍照抓图工具
├── prebuilt/m100-linux-7.4-boot.img # 预编译成品 Android boot.img（7.31 MiB，LZMA + BusyBox initramfs）
├── README.md                        # 英文说明
├── README.zh-CN.md                  # 中文说明（本文件）
└── LICENSE                          # GPL-2.0-only
```

---

## 快速体验（通过 Fastboot 无损临时启动）

> **安全红线**：动手前请务必完整备份原厂分区。**绝对不要**刷写 `xloader`、`bootloader`、`device`、`efs` 或 `mmcblk0boot0/1`。

1. 让 M100 进入 Fastboot 模式（`adb reboot bootloader`）。
2. 先在内存中临时启动测试（不改动机身 eMMC 任何分区）：
   ```bash
   fastboot boot prebuilt/m100-linux-7.4-boot.img
   ```
3. 432×244 屏幕将自动点亮并输出 Linux 控制台日志，同时电脑上会出现一个 USB RNDIS 网卡。
4. 将电脑端 RNDIS 网卡 IPv4 设为 `192.168.7.1/24`，即可连接眼镜（`192.168.7.2`）：
   - 救援 initramfs 模式：`telnet 192.168.7.2`
   - 已将 Debian 13 装入 `/dev/mmcblk1p13` 后：`ssh root@192.168.7.2`

如需永久刷入 `boot` 分区：
```bash
fastboot flash boot prebuilt/m100-linux-7.4-boot.img
fastboot reboot
```

---

## 从主线 Linux 7.4 源码自行编译

1. 拉取主线 Linux 7.4 源码：`git clone --depth 1 --branch v7.4 https://git.kernel.org/pub/scm/linux/kernel/git/torvalds/linux.git`
2. 应用 `patches/` 中的主线内核补丁集：
   ```bash
   git apply /path/to/vuzix-m100-mainline-linux/patches/*.patch
   ```
3. 拷贝板级适配文件到内核源码树：
   - `dts/omap4-vuzix-m100.dts` -> `arch/arm/boot/dts/ti/omap/`（并在该目录 `Makefile` 中添加 `omap4-vuzix-m100.dtb`）
   - `drivers/panel-vuzix-m100.c` -> `drivers/gpu/drm/panel/`（并在 `Kconfig` 与 `Makefile` 中接入 `CONFIG_DRM_PANEL_VUZIX_M100`）
   - `drivers/ov5650.c`、`drivers/bh6472.c` -> `drivers/media/i2c/`（并在 `Kconfig` 与 `Makefile` 中接入 `CONFIG_VIDEO_OV5650` 与 `CONFIG_VIDEO_BH6472`）
4. 基于 `omap2plus_defconfig` 合并 `config/m100_fragment.config`（务必保持 `CONFIG_KERNEL_LZMA=y` 以控制在 8 MiB 以内，保持 `CONFIG_OMAP_IOMMU=n` 避免 33 秒空载崩溃）。
5. 交叉编译：
   ```bash
   make ARCH=arm CROSS_COMPILE=arm-linux-gnueabihf- -j$(nproc) zImage ti/omap/omap4-vuzix-m100.dtb
   cat arch/arm/boot/zImage arch/arm/boot/dts/ti/omap/omap4-vuzix-m100.dtb > zImage-dtb
   ```
6. 按 Android v0 格式打包 `boot.img`（`base 0x80000000`、`kernel 0x80008000`、`ramdisk 0x81000000`、`tags 0x80000100`、`pagesize 2048`）。

---

## 关键适配与踩坑笔记

- **内嵌 initramfs**：由于解压后的主线 `Image` 体积较大，会覆盖 `0x81000000` 处的外部 ramdisk，因此将 BusyBox initramfs 通过 `CONFIG_INITRAMFS_SOURCE` 直接内嵌进内核，并开启 `CONFIG_KERNEL_LZMA=y` 压缩至 7.1 MiB。
- **Kopin 屏幕点亮要点**：需要 `reset-gpios = <&gpio2 9 GPIO_ACTIVE_HIGH>`（`gpio-41`）、启用 `&dsi2` 提供 DPI 时钟路由，并写入完整的 68 个 I2C 初始化寄存器及背光开启寄存器（`0x12=0x00, 0x13=0x00, 0x1f=0x0f, 0x1d=0xff`）。
- **OMAP4 IOMMU 空载崩溃**：关闭 `CONFIG_OMAP_IOMMU` 可彻底根治启动 33 秒后触发的 `iommu_fault_handler` 死机。
- **Wi-Fi 固件加载**：主线 `wl12xx` 需在 `/lib/firmware/ti-connectivity/` 中放置 `wl128x-fw-5-*.bin`（来自 Debian `firmware-ti-connectivity`）和 `wl128x-nvs.bin`，并在 `switch_root` 后对 SDIO 设备执行一次 unbind/bind 即可上线 `wlan0`。

## 开源协议

GPL-2.0-only（与 Linux 内核保持一致）。
