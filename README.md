# ZWRT U-Boot (ZX279133 / ZX279132)

基于 **U-Boot 2026.10** 的 **ZWRT 纯开源（GPL-2.0+）第二阶段链式引导程序**，面向中兴 `ZX279133` 与 `ZX279132` 平台光猫/路由器，内置 **单可执行文件自动安装器**、**零闭源 23 指令 L2 透传 PPU 微码**、**SPI-NAND / Denali 并行 NAND 运行时自动识别** 及 **HTTP + DHCP + DNS + Telnet 恢复界面**。

> **许可证**：本项目完全遵循 **GPL-2.0+**，不含任何中兴闭源微码二进制或非商业限制许可证代码。

---

## 一、为什么不会影响原厂 U-Boot 启动（防变砖架构）

本方案采用**“原厂 Stage-1/Stage-2 零改动 + 引导分区尾部空闲空间双槽链式加载”**架构，确保任何异常都不会破坏原厂启动链：

1. **原厂 Stage-1 / Stage-2 一字节不动**
   - 安装器与 U-Boot 内置硬件级写栅栏，**严格禁止擦写 `[0x000000 .. Slot A)` 区域**。
   - 仅利用引导分区尾部原本全 `0xFF` 的剩余空间放置双备份 `.uimg`（Slot A + Slot B）和 `G76P`/`ZWPT` 零磨损配置池。
2. **自动对齐多种中兴引导分区布局**

   | 布局 | 分区大小 | Slot A (256 KiB) | Slot B (256 KiB) | 配置池 (`G76P`/`ZWPT`) | 原厂 Env | 典型机型 |
   | --- | --- | --- | --- | --- | --- | --- |
   | `3m` | 3 MiB | `0x1c0000` | `0x220000` | `0x2a0000` (384 KiB) | `0x280000` (128 KiB) | G7615AV5 / G7615V2 / G7615 / F7615MV3 / F7615TV3 等 |
   | `3m-g7716v6` | 3 MiB | `0x200000` | `0x240000` | `0x2a0000` (384 KiB) | `0x280000` (128 KiB) | ZTE ZXHN G7716V6（避开 `0x140000`/`0x1a0000` 原厂签名 blob） |
   | `3m-4k` | 3 MiB (4K/256K) | `0x1c0000` | `0x200000` | `0x2c0000` (256 KiB) | `0x280000` (256 KiB) | ZTE ZXHN G100（512 MiB 4K 页 / 256K 块 SPI-NAND） |
   | `2m-512k` | 2 MiB | `0x0e0000` | `0x120000` | `0x160000` (128 KiB) | `0x180000` (512 KiB) | Star SG350H 等（自动识别 512 KiB Env） |
   | `2m-512k-early` | 2 MiB | `0x100000` | `0x140000` | 禁用 | `0x180000` (512 KiB) | Stage-2 止于 `0x100000` 前 + 512 KiB Env（如 CMCC FXM6000 V6F4.AA1.03） |
   | `2m-tail` | 2 MiB | `0x140000` (单尾槽) | `0x140000` (别名) | 禁用 | `0x180000` (512 KiB) | Stage-2 越过 `0x100000`（如 CMDC HX5-9saLite） |
   | `2m` | 2 MiB | `0x100000` | `0x140000` | `0x1a0000` (384 KiB) | `0x180000` (128 KiB) | SK-D847N / SK-D849L 等 2 MiB + 128 KiB Env 机型 |

3. **原厂 Env 完整保留 + 保底自动回退（含 `bootzpon` 机型自动无感冷启）**
   - 自动扫描原厂 Env CRC32，**100% 原样保留 MAC、SN、`mtdparts` 等全部原厂变量**。
   - **常规机型**：自动保存原始 `bootcmd` 到 `ub_orig_bootcmd`，并将 `bootcmd` 设为 `run ub_boot;<原厂 bootcmd>`，兼容 V3.0.6+ (`mtd read` + `bootm go wps`) 与 V2.0.x (`nand read` + `go 81000000 wps`) 双路回退。
   - **`bootzpon` 机型（如 ZX279132 G100）**：原厂 Stage-2 倒计时硬编码调用 `bootzpon` 且校验 `bootcmd` 前缀；安装器自动校验 Stage-1 `K*1024` 部分验签、`BTL#` 救砖及 Stage-2 `ADRP+ADD` / `cmd_tbl_t` / `Elf64_Rela` 唯一性后，保持原厂 `bootcmd`、Block 0 与 `[0x40000..0x40800)` 签名尾 **0 字节改动**，自动写入 22 字节 `run o;bootzpon` 分发钩子与全套 Env（`ub_ra`/`ub_rb`/`ub_v`/`ub_l`/`ub_go`/`ub_a`/`ub_b`/`o=run ub_a; run ub_b`/`bootdelay=3`），下一次重启即自动进入 ZWRT U-Boot，并支持 `--uninstall` / `--rollback` 一键无损还原。
4. **断电安全写序 + 6 重安全门禁**
   - 刷写前先做：DT `compatible` / SoC (`133s`/`132s`) 防错板校验 → 全分区坏块扫描 → Stage-2 边界校验 → 外源脏数据防撞 → 强制全量备份并读回比对。
   - 安装写序严格遵循 **`Slot B → Slot A → Env`**（Env 最后切换，中途断电原厂引导不受任何影响），每块擦写后立即读回比对，结束再做全分区逐字节 `memcmp`。
   - 随时支持 **`--uninstall`**（一键清除双槽并还原原厂 `bootcmd`）或 **`--rollback <备份.bin>`**（仅回滚 Slot A/B 与 Env，不碰 Stage-1/2）。

---

## 二、单可执行文件一键安装与设置

> **⚠️ 未验证机型安全红线（必读）**：
> - **仅「七、支持机型矩阵与验证状态说明」中已标注实机验证通过的机型**建议直接执行 `--flash` 写入闪存。
> - **所有未经实机证实的机型，请务必优先由具备 TTL 串口的机器按「四、TTL 串口零风险测试教程」进行纯内存加载测试（0 字节写 Flash，断电即恢复）**，确认 Flash 识别、网口/WebUI 与内核引导全部正常后再刷入闪存！
> - 万一已在未验证机型上刷入且无法进入 WebUI，原厂一阶段 U-Boot 并未被改动任何字节，可按 **「四.5 刷入后无法进入 Web 时的 TTL 原厂 Env 紧急还原教程」** 直接读取安装器自动保存在原厂 Env 中的 `ub_orig_bootcmd` 秒级还原。

安装器 `zwrt-uboot-install-<board>` 是静态链接的 ARM64 ELF 单文件（约 320~390 KiB，内嵌对应机型 `.uimg`，**零外部依赖**，无需 Python / `nandwrite` / `flash_erase`）。

### 1. 基础刷入流程
```sh
# 1) 传单文件到路由器 /tmp
scp out/zwrt-uboot-install-g7615av5 root@192.168.1.1:/tmp/
chmod +x /tmp/zwrt-uboot-install-g7615av5

# 2) 先做只读体检（0 字节写入，自动定位 /dev/mtdX、布局、坏块、Env）
/tmp/zwrt-uboot-install-g7615av5 --check

# 3) 一键刷入（自动备份原引导至 /tmp/zwrt-boot-backup-*.bin 并全盘校验）
#    - 在原厂系统下（boot/u-boot 分区默认可写）：直接执行
/tmp/zwrt-uboot-install-g7615av5 --flash

#    - 在 ZWRT/OpenWrt 下（DTS 默认对 u-boot/boot 设 read-only;）：先加载官方 kmod-mtd-rw 解锁
insmod mtd-rw i_want_a_brick=1
/tmp/zwrt-uboot-install-g7615av5 --flash
rmmod mtd-rw
#    - 若当前第三方 OpenWrt/LEDE 或 initramfs 镜像未预装 kmod-mtd-rw（导致 /dev/mtd0 只读）：
#      可通过 TTL 内存试跑进入本 U-Boot Web Failsafe，使用 /uboot-update 写入双槽/尾槽，
#      并在原厂 U-Boot 下配合 WebUI /env/export-stock 或 setenv/saveenv 写入链式 Env。
```

> **强烈建议**：刷完重启前，把自动生成的 `/tmp/zwrt-boot-backup-<board>-*.bin` 通过 `scp` 拉回电脑长期留底。

### 2. 安装器常用功能与参数速查

| 功能 | 命令示例 | 说明 |
| --- | --- | --- |
| 只读体检 | `./zwrt-uboot-install-<board> --check` | 默认动作，不写 Flash，检查分区/布局/坏块/Env |
| 一键安装 / 幂等升级 | `./zwrt-uboot-install-<board> --flash` | 自动跳过未变化块（减少 NAND 磨损） |
| **自定义恢复 WebUI IP** | `./zwrt-uboot-install-<board> --flash --ip 192.168.10.1` | 修改内嵌 `.uimg` 的 `ZWRTIP0` 并重算 CRC32（合法范围 `192.168.<0..254>.1`） |
| 指定备份路径 + 刷完重启 | `./zwrt-uboot-install-<board> --flash --backup /tmp/orig.bin --reboot` | 仅在 100% 读回校验通过后自动重启 |
| **一键卸载还原原厂** | `./zwrt-uboot-install-<board> --uninstall` | 还原 `ub_orig_bootcmd`，将 Slot A/B 擦回 `0xFF`，保留原厂 Env 与 `G76P` 池 |
| 从备份精确回滚 | `./zwrt-uboot-install-<board> --rollback /tmp/orig.bin` | 核验 Stage-1/2 一致后仅恢复 Slot A/B 与 Env |
| **原地导出 `.uimg`** | `./zwrt-uboot-install-<board> --export-uimg /tmp/uboot.uimg` | 只读分区也可用，供 TTL 串口 TFTP 纯内存试跑 |
| 原地导出缝合镜像 | `./zwrt-uboot-install-<board> --export-stitched /tmp/boot-zwrt.bin` | 只读分区也可用，读取本机 `mtd` 离线生成完整镜像 |
| 手动指定 MTD 设备 | `--mtd /dev/mtd0` | 覆盖 `/proc/mtd` 自动识别 |
| 离线主机仿真测试 | `./inst-host --sim-file dump.bin --flash --sim-out out.bin` | 零风险在电脑上模拟全流程并验证输出 |

---

## 三、各项功能使用与设置方法

### 1. 如何进入 WebUI 恢复模式（无需“断电按住 3 秒”）

支持 **5 种触发方式**：

1. **开机 5 秒窗口轻按按键（最常用）**：
   - 正常开机进入 ZWRT U-Boot 后，**LOS 红灯会规律闪烁 5 秒**（`250ms` 周期）。
   - 在这 5 秒内轻按机身上任意恢复键（如 G7615AV5 的 **`Reset` / `WPS` / `WLAN`**，SG350H 的 **`Reset`**；仅需 **15ms** 防抖），看到 LOS 灯转为 **80ms 快速急闪**即可松手，立即进入 WebUI。
   - 若习惯通电前按住按键也同样生效，看到急闪松手即可。
2. **网络远程拦截（免起身按按键）**：
   - 5 秒窗口内插着 LAN 网线时，U-Boot 会自动监听 **UDP 端口 `:37541`** 拦截包，无需触碰机身按键。
3. **零磨损 Warm-Cookie 热重启**：
   - Linux 下可向 `/chosen/zwrt,warm-cookie` 对应保留物理地址（`ZX279133`: `0x8fafff80`，自动注入 `/reserved-memory` `no-map`；`ZX279132`: `0x9fffff80`）写入 `"SYZH"` 标记后 `reboot`，下次重启零 Flash 写入直进 WebUI。
4. **TTL 串口打断与手动启动**：
   - 在 5 秒 LOS 闪烁窗口内，TTL 串口按 **Enter / 空格**（或任意可见字符）直接进入 WebUI Failsafe，按 **`Ctrl-C`** 直接退回 U-Boot CLI；也可在 CLI 中手动输入 `httpd`。
5. **只读探针版（`*_probe`）**：
   - `*_probe` 镜像是**编译期只读探测版**（100% 锁死 Flash 写入，开机无条件直进 WebUI），专用于新机型摸底与排错，无法通过开关取消；日常刷机请务必选择**不带 `_probe` 后缀的正式版**。
   - **若误刷 `*_probe` 如何退出**：① 无 TTL 时，可先在 `http://192.168.1.1` 点击 **`启动 Flash`** 尝试引导现有系统；若无法启动，**务必先在 WebUI 使用只读备份功能导出全闪存备份**（防止后续 `initramfs` 内核自动挂载/格式化 `ubi` 覆写原厂系统），再上传对应机型含 `kmod-mtd-rw` 的 ZWRT `initramfs` FIT 镜像点击 **`0写入内存直启`**（`/boot-ram`）进 Linux，先执行 `insmod mtd-rw i_want_a_brick=1` 解锁只读引导分区，再运行**非 `_probe` 正式版安装器** `zwrt-uboot-install-<board>`（`--flash --force-board --reboot` 替换为可写正式版，或 `--uninstall --force-board` 还原原厂）；② 有 TTL 时，更稳妥的方式是在上电原厂 Stage-2 打断执行 `run ub_orig_bootcmd` 临时回到原厂 Linux 后，再运行正式版安装器 `--flash --force-board --reboot` 或 `--uninstall --force-board`（不要在精简原厂 CLI 中手工 `setenv bootcmd "$ub_orig_bootcmd"`，部分版本不支持引号包裹分号 `;`）。（注：中兴原厂 Linux 的 `/proc/device-tree/compatible` 普遍上报通用 `'zte,132s'`/`'zte,133s'`，确认机身型号与 SoC 无误后加 `--force-board` 即可。）

### 2. WebUI 网络连接与自定义恢复 IP
- 进入 `httpd` 恢复模式后，U-Boot 内置全套服务：**HTTP (`:80`) + DHCP (`:67`) + DNS (`:53`) + Telnet (`:23`)**。
- **自动获取 IP**：电脑网线直连任意可用 LAN 口（含 2.5G LAN1 与千兆 LAN2~4），默认自动分配 `192.168.<x>.x` 地址，浏览器访问 **`http://192.168.1.1`** 或 **`http://failsafe.lan`**。
- **手动静态 IP（保底）**：若未获取到 DHCP，将电脑有线网卡设为同网段静态 IP（如 U-Boot 为 `192.168.1.1` 则设电脑为 `192.168.1.2 / 255.255.255.0`）。
- **永久修改默认恢复 IP**：重新运行一次安装器加 `--ip 192.168.<0..254>.1` 即可（幂等更新，不影响现有系统与原厂 Env）。

### 3. WebUI / 命令行主要功能
- **刷写固件**：在 WebUI 页面直接上传 ZWRT `sysupgrade` / `kernel` / `ubi` 镜像（支持大文件流式刷写，受写栅栏保护，**严禁覆写原厂只读分区**）。
- **自定义分区表（`ZWPT` 零磨损配置池）**：配置保存在引导分区尾部的 `G76P`/`ZWPT` 轮转块中，支持断电原子切换，不会改动原厂 Env 或 Stage-2；未保存自定义分区表时默认透传内核自带 DTS 分区表。
- **Telnet 远程维护**：恢复模式下可直接 `telnet 192.168.1.1` 进入交互式 U-Boot 命令行，免拆机接串口调试。
- **串口常用命令**：
  - `httpd`：手动启动 WebUI + DHCP + Telnet + DNS 恢复服务
  - `zwrtboot auto`：执行标准 5 秒窗口 + 自动引导 ZWRT 内核
  - `zwrtled`：测试面板 LED / 移位寄存器指示灯
  - `reset`：软重启

---

## 四、TTL 串口零风险测试教程（不写 Flash，纯 RAM 试跑）

在正式写入 Flash 前，或适配新机型时，**强烈推荐先用 TTL 串口通过 TFTP 把 `.uimg` 加载到内存试跑**——重启即恢复原厂，**0 变砖风险**。

### 1. 硬件接线与串口参数
- 使用 **3.3V USB-TTL**（严禁 5V），仅接 **`GND` / `TX` / `RX`** 三线（**不要接 `VCC` 供电脚**）。
- 串口参数：**`115200` 波特率、`8N1`、无硬件/软件流控**。

### 2. 导出 `.uimg` 并架设 TFTP 服务器
- 从源码编译产物 `out/u-boot-zwrt-<board>.uimg` 获取，或直接从单文件安装器抽出：
  ```sh
  ./zwrt-uboot-install-<board> --export-uimg u-boot-zwrt.uimg
  ```
- 将电脑网线连到路由器 LAN 口，电脑设为静态 IP `192.168.1.100 / 255.255.255.0`，在电脑上启动 TFTP 服务（如 `tftpd64` / macOS `tftp`），把 `u-boot-zwrt.uimg` 放到 TFTP 根目录。

### 3. 原厂 U-Boot 串口打断并纯内存试跑
通电并在串口狂按回车/空格打断原厂倒计时，进入原厂 U-Boot 提示符后：

```text
setenv ipaddr 192.168.1.1
setenv serverip 192.168.1.100

# 注意：.uimg 入口为 0x81000000，TFTP 必须下载到 0x89200000 避免内存自覆盖！
tftpboot 0x89200000 u-boot-zwrt.uimg
bootm start 0x89200000
bootm loados
dcache flush
icache flush
```

随后按需选择下面 **3 种试跑模式之一**（**V3.0.6 / SG350H** 用 `bootm go`，**旧版 V2.0.x** 用 `go 81000000`）：

- **模式 A：直进 WebUI 恢复模式（推荐首次测网口/2.5G/DHCP/WebUI）**
  ```text
  bootm go httpd
  # 若原厂无 bootm go 或无响应，改用：
  go 81000000 httpd
  ```
- **模式 B：模拟正常开机链式启动（测 5 秒 LOS 闪烁、按键拦截、自动进 ZWRT）**
  ```text
  bootm go wps
  # 或：
  go 81000000 wps
  ```
- **模式 C：直进 ZWRT U-Boot 命令行（测 Flash 识别、LED、网卡寄存器、手动命令）**
  ```text
  bootm go
  # 或：
  go 81000000
  ```

### 4. TTL 试跑验收检查清单
1. 串口正常打印 `ZWRT` 机型横幅、`EL3`/`EL2`、`SPI-NAND` 或 `Denali-NAND` 识别信息（容量 / 擦除块 / ECC 状态）。
2. 网口链路正常（2.5G LAN1 与千兆 LAN2~4），电脑能自动获取 DHCP 并打开 `http://192.168.1.1`。
3. 触发模式 B 时，5 秒倒计时后能正常加载并启动 ZWRT Linux 内核；进系统后执行 `ls /proc/device-tree/chosen/` 可看到 `zwrt,uboot-version` 与 `zwrt,warm-cookie`。
4. 全部正常后再用单文件安装器 `--flash` 持久化写入。

### 5. 刷入后无法进入 Web 时的 TTL 原厂 Env 紧急还原教程

由于安装器**从不修改原厂 Stage-1 / Stage-2 引导代码**，且在安装时已将你机器原本的完整启动命令自动备份在原厂 Env 变量 **`ub_orig_bootcmd`** 中：即便刷入后二段 U-Boot 网口不通、无法进入 WebUI 甚至卡死，只需接上 TTL 串口即可在**原厂一阶段 U-Boot** 下无损还原：

1. **打断第一阶段（原厂）U-Boot 倒计时**
   - 断电重开，在串口刚打印原厂 `U-Boot 2021.01` / `Hit any key to stop autoboot:` 的**第一时间**（在执行 `NAND read` / `mtd read` 跳入二段 `ZWRT-2026.10` 之前）连续按回车或空格，停在原厂提示符（如 `=>` 或 `ZXIC>`）。
2. **读取并核对安装器自动保存的原厂 `ub_orig_bootcmd`**
   ```text
   printenv ub_orig_bootcmd
   printenv bootcmd
   ```
   串口会直接打印出刷机前保存的完整原厂启动命令（例如 `ub_orig_bootcmd=nand read ...` 或 `mtd read ...; bootm ...`）。
3. **选择「单次直启系统卸载」或「原厂串口直接永久还原 Env」**
   - **方法 A（推荐，最稳妥）：单次绕过二段直启 Linux，再用安装器一键卸载**
     ```text
     # 不改 Flash，直接执行保存的原厂启动命令进入原有 Linux 系统
     run ub_orig_bootcmd
     ```
     进入系统后（如 OpenWrt 需先 `insmod mtd-rw i_want_a_brick=1`），执行：
     ```sh
     /tmp/zwrt-uboot-install-<board> --uninstall
     # 或用刷机前留底的全量备份精确回滚：
     /tmp/zwrt-uboot-install-<board> --rollback /tmp/zwrt-boot-backup-*.bin
     ```
   - **方法 B（二段与系统均进不去时）：直接在原厂 U-Boot 串口还原 `bootcmd` 并 `saveenv`**
     ```text
     # 1) 将 ub_orig_bootcmd 还原回 bootcmd（务必保留双引号，防止含分号 ; 的命令被截断执行！）
     setenv bootcmd "${ub_orig_bootcmd}"

     # 2) 【必做】先打印核对 bootcmd 已完整恢复为原厂命令、且不为空！
     #    （若个别旧版原厂 U-Boot 未展开引号内变量，请直接用单引号粘贴第 2 步查到的原文：
     #     setenv bootcmd '<粘贴 printenv ub_orig_bootcmd 显示的等号后完整内容>'）
     printenv bootcmd

     # 3) （可选）清理二段链式加载辅助变量
     setenv ub_boot; setenv ub_a; setenv ub_b; setenv ub_am; setenv ub_bm
     setenv ub_ra; setenv ub_rb; setenv ub_ma; setenv ub_mb
     setenv ub_v; setenv ub_l; setenv ub_go; setenv ub_orig_bootcmd

     # 4) 再次确认 printenv bootcmd 无误后写回原厂 Env 并重启，即彻底恢复原厂引导
     printenv bootcmd
     saveenv
     reset
     ```
   - **方法 C（终极兜底）：原厂 U-Boot 下通过 TFTP 刷回备份镜像中的原厂 Env 扇区**
     若刷机前已将 `/tmp/zwrt-boot-backup-*.bin` 留底到电脑 TFTP 目录，也可在原厂 U-Boot 下 `tftpboot 0x89200000 zwrt-boot-backup.bin`，对照第一节布局表仅将原厂 Env 区间（`3m` 布局：`0x89480000 -> Flash 0x280000` 长度 `0x20000`；`2m-512k` 布局：`0x89380000 -> Flash 0x180000` 长度 `0x80000`；`2m` 布局：`0x89380000 -> Flash 0x180000` 长度 `0x20000`）擦写还原。

---

## 五、从源码编译

### 1. 环境要求
- Linux 或 macOS（macOS 需 GNU `make` / `gmake` 与 `openssl@3`）
- ARM64 交叉工具链（推荐使用 OpenWrt/ZWRT 工具链 `aarch64-openwrt-linux-musl-`）

### 2. 编译单个机型 `.uimg` 与单文件安装器
以 `g7615av5` 为例（其他机型将 `g7615av5` 替换为 `g7615v2`、`g7615`、`sg350h`、`f7615mv3` 等，见 `configs/zte_*_defconfig`）：

```bash
export CROSS_COMPILE=/path/to/aarch64-openwrt-linux-musl-

# 1) 编译 U-Boot 并打包 256 KiB 内独立 .uimg
make O=out/build_g7615av5 zte_g7615av5_defconfig
make O=out/build_g7615av5 -j$(nproc) u-boot.bin
out/build_g7615av5/tools/mkimage -A arm64 -O u-boot -T standalone -C none \
  -a 0x81000000 -e 0x81000000 -n "ZWRT-2026.10-g7615av5" \
  -d out/build_g7615av5/u-boot.bin out/u-boot-zwrt-g7615av5.uimg

# 2) 打包零依赖静态 ARM64 单可执行文件安装器（自动从对应 DTS 提取 compatible 防误刷）
./tools/zwrt_zte/build_installer.sh \
  out/u-boot-zwrt-g7615av5.uimg \
  out/zwrt-uboot-install-g7615av5
```

如需编译只读探针版，使用 `zte_<board>_probe_defconfig` 即可。

### 3. 运行主机自动化回归测试
```bash
python3 tools/zwrt_zte/test_zwrt_uboot_host.py out/u-boot-zwrt-*.uimg
```
覆盖 `3m` / `2m` / `2m-512k` 布局对齐、`G76P` 池保留、IP 重算 CRC32、跨 SoC 防错板、外源数据防撞、`bootzpon` 门禁、卸载与回滚全链路仿真。

---

## 六、新机型适配完整教程（从未知单板盲探到正式安装器）

仓库已将所有单板参数与核心驱动彻底解耦为 **`board/zte/zx27913x/profiles/<slug>.h` 一机一档** + **`tools/zwrt_zte/overrides/<slug>.json` 可选覆盖** 架构。适配一台全新的 `ZX279133` 或 `ZX279132` 光猫无需改动任何核心驱动 C 代码，按以下五步即可零风险完成。

### 第 1 步：准入检查与原厂信息留底（必做）
1. **确认是否属于 `2m` / `3m` 链式加载机型**：
   - 在原厂系统或原厂 U-Boot 中查看首个引导分区（`u-boot` / `boot`，通常为 `mtd0` 或 `mtd1`）大小：
     - **`0x00300000`（3 MiB）** 或 **`0x00200000`（2 MiB）**：**完全支持**本方案尾部双槽链式加载。
     - **`0x00100000`（1 MiB）**（如 `SR1010` / `SR7420` 纯路由器）：无尾部双槽空间，**不适用**本链式加载方案（生成器会自动跳过）。
2. **留底原厂引导分区与分区表**：
   - 在原厂 Linux / Telnet 下先完整导出引导分区、`mtdparts` 与原厂 FDT 到电脑妥善保存：
     ```sh
     cat /proc/mtd
     dd if=/dev/mtd0 of=/tmp/mtd0_boot_backup.bin
     # 若存在 /sys/firmware/fdt 一并导出：
     [ -e /sys/firmware/fdt ] && cp /sys/firmware/fdt /tmp/stock_fdt.dtb
     ```

### 第 2 步：未知单板 TTL 纯内存零风险盲探（尚无 Linux DTS 时）
如果这台新机器还没有现成 OpenWrt / ZWRT `.dts`，先通过 TTL 串口把 **100% 物理写锁死的通用只读探针** 加载到内存运行（**0 字节写 Flash，断电即恢复**）：

1. **在原厂 U-Boot 串口按任意键中断，TFTP 加载通用探针**：
   ```text
   setenv ipaddr 192.168.1.1; setenv serverip 192.168.1.100
   # ZX279133 机型加载 u-boot-zwrt-zx279133_probe.uimg；ZX279132 加载 u-boot-zwrt-zx279132_probe.uimg
   tftpboot 0x81000000 u-boot-zwrt-zx279133_probe.uimg

   # 新版原厂 U-Boot (V3.0.6+)：
   bootm start 0x81000000; bootm loados; bootm go
   # 若报子命令不支持（旧版 U-Boot V2.0.x，跳过 0x40 字节 uImage 头直跳）：
   go 0x81000040
   ```
2. **在探针 CLI 下采集全量硬件指纹**：
   ```text
   zwrtprobe          # 一键输出 SoC、Boot Strap(SPI-NAND/Denali)、原厂 Pinctrl 快照、原厂 FDT、PSCI Stage-2、MDIO0/1 扫描与 ZX279201 探测报告
   zwrtnet            # 查看 2.5G LAN1 (Direct-SoC / ZX279201) 与片内千兆 (0x0a..0x0d) 链路及 SerDes/XPCS 寄存器
   zwrtnand info      # 查看闪存型号、JEDEC ID、页/块几何与尾块 BBT
   zwrtkey            # 按住面板 Reset / WPS / WiFi 键实时定位按键 GPIO 编号与高低有效极性
   zwrtled            # 测试面板 GPIO LED 或 74HC595 移位寄存器灯位
   ```
   > 采集到的串口日志可直接喂给 `python3 tools/zwrt_zte/parse_zwrtprobe_log.py <串口日志.txt>` 辅助核对引脚复用、MDIO 总线及分区参数。

### 第 3 步：生成分离式单板配置（支持 DTS 自动生成与纯手写两种方式）

#### 方式 A：从 ZWRT / OpenWrt `.dts` 一键生成（推荐）
1. **放入设备树文件**：
   将新机型的 `.dts`（命名格式 `zx279133-<vendor>-<model>.dts` 或 `zx279132-<vendor>-<model>.dts`，例如 `zx279133-star-sg651h.dts`）放入 `tools/zwrt_zte/dts/`。
   - 若多个厂商存在同名后缀（如 `cmdc-hx5-fm1pro` 与 `zte-hx5-fm1pro`），生成器会自动附加厂商前缀消歧（`cmdc_hx5_fm1pro` / `zte_hx5_fm1pro`）。
2. **（按需）添加单板特例覆盖 `tools/zwrt_zte/overrides/<slug>.json`**：
   绝大多数硬件特征（SPI-NAND vs Denali、`2m`/`3m` 引导分区、`mtd-concat` 分段 UBI、`MDIO0`/`MDIO1` 外置 PHY 地址及复位 GPIO、第 4 路片内千兆 `SMAC0 phy@0x0a`、多段 RO 空洞围栏、`74HC595` 灯板等）均由生成器编译二进制 FDT 自动识别。仅当存在 Linux DTS 无法体现的原厂 U-Boot 特例时，才需新建 `tools/zwrt_zte/overrides/<slug>.json`：

   | 可选覆盖字段 | 类型 / 示例 | 用途说明 |
   | --- | --- | --- |
   | `stock_env_size` | `524288`（512 KiB） | 显式标注已知 `2m-512k` 原厂 Env 大小（如 `sg350h.json`；未设时 `2m` 机型在运行时也会按 `0x180000` 流式 CRC32 自动识别 `512K`/`128K`） |
   | `nand_page_size` | `4096` | 4 KiB 页 / 256 KiB 擦除块大闪存机型（如 `g100s_17n3.json`，默认自动锁死 `mtd1` 写仅开放纯内存测试） |
   | `ext_phy_mdio_bus` | `0` / `1` / `255` | 强制指定外置 2.5G PHY 所在 MDIO 总线（`0`=`MDIO0`，`1`=`MDIO1`，`255`=无外置 2.5G PHY） |
   | `ext_phy_addr` | `1` / `5` / `7` | 强制指定外置 2.5G PHY 的 MDIO 地址 |
   | `has_ext_lan1` | `1` / `0` | 设为 `0` 时关闭 `CONFIG_ZTE_ZX27913X_LAN1_2G5`（适用于 `g7611v2` 等纯 4×片内千兆机型） |
   | `phy_rst_gpio` | `16` / `36` / `-1` | 覆盖外置 2.5G PHY 硬件复位 GPIO（注意：**切勿把 `ZX279201` 交换机复位脚误填为 PHY 复位脚**） |
   | `phy_rst_active_low` | `1` / `0` | 外置 PHY 复位极性（`1`=低电平复位，`0`=高电平复位，如 `sg651h`） |
   | `phy_rst_release_only` | `1` / `0` | 设为 `1` 时若外置 PHY 已响应则仅释放复位不二次脉冲（如 `g7615.json`） |
   | `has_dts_tail_bbt` | `1` / `0` | 覆盖闪存尾部是否存在原厂 NAND BBT（尾部为 `GN25L95_datas` 光模块校准区时应为 `0`） |
   | `openwrt_device` | `"skyworth_sk-d849n-cu"` | 对齐 OpenWrt `target/linux/zte/image/boards/` 中的 `Device/<name>` 名称 |

3. **执行一键生成**：
   ```bash
   python3 tools/zwrt_zte/zwrt_dts_to_uboot.py --uboot-root .
   ```
   自动生成并同步以下分离文件（核心驱动与其他单板文件 **0 改动**）：
   - `board/zte/zx27913x/profiles/<slug>.h`（该机型独立硬件档案）与 `profiles/select.h`、`Kconfig.boards`
   - `arch/arm/dts/<soc>-<vendor>-<model>-uboot.dts` 与 `arch/arm/dts/Makefile`
   - `configs/zte_<slug>_defconfig`（正式版）与 `configs/zte_<slug>_probe_defconfig`（单板只读探针版）
   - `tools/zwrt_zte/zwrt_boards_manifest.json` 及 `tools/zwrt_zte/zwrt_integration/` OpenWrt 集成包清单

#### 方式 B：无 Linux DTS 时纯手写独立单板档案
若暂不编写完整 Linux DTS，可直接复制最接近的 `board/zte/zx27913x/profiles/<参考机型>.h` 为 `profiles/<new_slug>.h`，按第 2 步 `zwrtprobe` 结果修改 `BOARD_MTD1_SIZE`、`BOARD_EXT_PHY_MDIO_BUS`、`BOARD_EXT_PHY_ADDR`、`BOARD_HAS_ZX279201`、`BOARD_RESET_KEY_GPIO`、`BOARD_FENCE_START`、`BOARD_DTS_FENCE_END`、`BOARD_USER_PART_ITEMS` 与 `BOARD_RO_PART_ITEMS`，并在 `Kconfig.boards`、`profiles/select.h` 与 `configs/zte_<new_slug>_defconfig` 中注册即可（未显式定义的可选宏均由 `zwrt_board_profiles.h` 提供安全默认值）。

### 第 4 步：编译新机型固件、安装器与主机防砖回归测试
```bash
SLUG=<你的新机型slug>
export CROSS_COMPILE=/path/to/aarch64-openwrt-linux-musl-

# 1) 先编单板只读探针版（100% 锁死 Flash 写操作）与正式版
for t in "${SLUG}_probe" "${SLUG}"; do
  make O="out/build_${t}" "zte_${t}_defconfig"
  make O="out/build_${t}" -j$(nproc) u-boot.bin
  "out/build_${t}/tools/mkimage" -A arm64 -O u-boot -T standalone -C none \
    -a 0x81000000 -e 0x81000000 -n "ZWRT-2026.10-${t}" \
    -d "out/build_${t}/u-boot.bin" "out/u-boot-zwrt-${t}.uimg"
done

# 2) 打包零依赖静态 ARM64 单文件安装器（自动从 manifest 读取 SoC 与 compatible 防错刷）
./tools/zwrt_zte/build_installer.sh --board "${SLUG}" \
  "out/u-boot-zwrt-${SLUG}.uimg" \
  "out/zwrt-uboot-install-${SLUG}"

# 3) 【必跑】执行主机仿真回归测试（校验 .uimg 体积 <= 256 KiB、头部 CRC 与安装器 6 重门禁）
python3 tools/zwrt_zte/test_zwrt_uboot_host.py "out/u-boot-zwrt-${SLUG}.uimg"
```

### 第 5 步：真机五步渐进式安全验收（严禁跳过纯内存阶段直接刷 Flash！）
1. **阶段 1 — 纯内存跑正式版 `.uimg` 验外设与打断（0 写入）**：
   - 原厂 U-Boot 下 `tftpboot 0x81000000 u-boot-zwrt-<slug>.uimg` 并跳转启动：
   - 核对串口打印的 **NAND 容量/ECC/围栏区间 `[BOARD_FENCE_START..fence_end)`** 与 **PSCI Stage-2 SRAM `VERIFIED`**；
   - 测试 **5 秒红灯闪烁窗口内按实体 `Reset` 键** 及 **TTL 串口按回车 / `Ctrl-C`** 能否可靠打断进入 Web Failsafe / CLI；
   - 依次插线测试 **2.5G LAN1 与全部千兆 LAN 口** `ping 192.168.1.1` 及浏览器打开 `http://192.168.1.1`。
2. **阶段 2 — 纯内存测试 `zwrtboot auto` 引导 Linux**：
   - 在二段 CLI 执行 `zwrtboot auto`（或在 WebUI 上传 OpenWrt `initramfs` 选 **「0写入内存直启」**），确认能正常引导 Linux 且多核 SMP（PSCI）与 MTD 分区挂载全部正常。
   - **⚠️ 重要提醒**：U-Boot 加载并跳转 `initramfs` 本身不写 Flash，但 **ZWRT/OpenWrt `initramfs` 内核启动后可能自动挂载/初始化 `mtd7`（`ubi` 分区）**，从而覆盖原厂 `kernel1`/`kernel2`/`framework` 等系统分区。如需完整保留原厂系统，务必先在阶段 1 通过 WebUI 备份整片 Flash（`full-flash`）后再启动 `initramfs`！
3. **阶段 3 — 安装器 `--check` 只读体检（0 写入）**：
   - 将 `zwrt-uboot-install-<slug>` 传入系统 `/tmp`，执行 `/tmp/zwrt-uboot-install-<slug> --check`，确认自动识别出的 `3m` / `2m` / `2m-512k` / `2m-tail` 布局、Stage-1/Stage-2 边界、Slot A/B 空闲区与原厂 Env CRC32 全部 `PASS`。
   - **说明（原厂 U-Boot V3.0.5P1N2 等精简 CLI）**：部分原厂 U-Boot 没有 `go` 命令（仅支持 `bootm go wps`），且交互式 `setenv` 不支持用引号包裹分号 `;`。优先使用单文件安装器 `--flash` 或 WebUI `/env/export-stock` 写入二进制 Env（默认自动优先 `bootm go wps` 并兼容回退 `go 81000000 wps`）；若在串口交互式 `setenv`，可将 `dcache flush` / `icache flush` 拆成独立变量（如 `ub_df`/`ub_if`）。
4. **阶段 4 — 正式刷入双槽并验证冷启动与 `zwrtip`**：
   - 将刷机备份 `/tmp/zwrt-boot-backup-*.bin` 拷回电脑留底后执行 `--flash`；断电冷启动确认自动链式进入二段并引导系统，同时在二段测试 `zwrtip 192.168.0.1`（或 WebUI 双槽 `B+A` 自更新）正常落盘。
5. **常见硬件踩坑速查**：
   - **2.5G 通但全部千兆口断网（`ge_bmsr=0x0`）**：外置 2.5G PHY 实际挂在 `MDIO1`（`p2-0/p2-1`），误将 `BOARD_EXT_PHY_MDIO_BUS` 配成了 `0` 导致外部 `mdio0_pins` 干扰片内 GEPHY 总线；改为 `MDIO1`（`1U`）即解。
   - **插电按住 `Reset` 键无法进 Failsafe**：核对按键是否为 `GPIO 0` 且该板并非 `74HC595` 移位寄存器灯板（`BOARD_LED_IS_SR=0`），确保 `BOARD_RESET_KEY_GPIO` 正确设为 `0`。
   - **`zwrtip` 报 `REFUSED mtd1 slot write`**：说明现场 `mtd1` 原厂 Stage-2 尾部越过 `Slot A` 或 `0x180000`/`0x280000` 原厂 Env CRC32 与标准布局不符，安全门禁已自动拦截防砖，请先导出 `mtd0/mtd1` 镜像核查实际偏移，切勿强行绕过门禁。

欢迎验证通过后提交 PR（附上 `profiles/<slug>.h` / `.dts` 与真机串口启动日志），将机型移入下方「已实机完整验证」列表！

---

## 七、支持机型矩阵与验证状态说明（共 35 款 PON ONU + 2 款通用探针 = 72 个构建目标）

- **✅ 已实机完整验证（可直接使用单文件安装器 `--flash`）**：
  - `ZTE ZXHN G100`（`zte_g100`：`ZX279132` + 512 MiB 4K 页 / 256K 块 `HYF4GQ4UAACBE` SPI-NAND + `3m-4k` + `HD3SS3212` SerDes Mux `MDIO0 RTL8221B@1` 2.5G + 4×1G + `16M kernel + 469M ubi`）：单文件安装器 `zwrt-uboot-install-g100` 自动写入双槽、22B `bootzpon` 分发钩子与全套 Env（`ub_a`/`ub_b`/`o`/`bootdelay=3`），断电冷启直进二段、WebUI 双槽自更新、2.5G/1G 网络与 Linux 7.3.10 引导全通过。
  - `ZTE ZXHN G301`（`zte_g301`：`ZX279132` + 1 GiB DDR `patch=bef80000` + 256 MiB 2K 页 SPI-NAND + `3m` + `MDIO0 RTL8226@1` 2.5G `lan1` + 3×1G `lan2..4` + 13 路 GPIO LED + `Reset(IO26)` + `12M kernel + 104M rootfs + 115M rootfs_data`）：社区作者真机刷写冷启、Linux 7.3.10 引导、XG-PON O5、Wi-Fi、LED 与重复 `sysupgrade` 持久化验证通过（#15；合入时已同步 `fxfall/ZWRT` 规范 DTS `770b9f0ccf` 清理原 PR 的 G100 残留配置并重新生成）。
  - `ZTE ZXHN F7615TV3 (4M layout)`（`zte_f7615tv3_4m`：`ZX279133` + 256 MiB 2K 页 SPI-NAND + `3m` + 4 MiB 校准分区布局（`parameter tags` 4M @`0x500000`、`wlan` 4M @`0x900000`、`usercfg` 8M @`0xd00000`、`dbus` 2M @`0x1500000`）+ 直连 `MDIO0 RTL8221B@1` 2.5G `lan1` + 3×1G `lan2..4` + 5 路 GPIO LED + `Reset(IO0)`）：社区作者真机冷启链式引导、Failsafe WebUI/DHCP/Telnet、双槽回退与更新、`zwrtip`、重复 `sysupgrade` 及完整卸载验证通过（#23/#24）。
  - `ZTE ZXHN G7716V6`（`zte_g7716v6`：`ZX279133` + 1 GiB DDR `patch=bff70000` + 256 MiB SkyHigh 2K 页 SPI-NAND + `3m-g7716v6`（槽位 `0x200000`/`0x240000` 避开 `0x140000`/`0x1a0000` 双签名 blob）+ `ZX279201` + `MDIO1 ZX279051@1` 2.5G + 3×1G + `QCN9224` Wi-Fi 7 + `GN28L97` BOSA + `UX3326` 下行 FTTR）：单文件安装器 `--check`/`--flash` 全片读回校验、WebUI Failsafe 与链式引导 ZWRT Linux 7.3.10 验证通过（#19）。
  - `ZTE ZXHN G7615AV5`（`zte_g7615av5`：`ZX279133` + SPI-NAND + `3m` + `ZX279201` + `MDIO0 RTL8221B@1` 2.5G + 3×1G）：单文件安装器刷写、按键/远程打断、`zwrtip`、2.5G/1G 全网口 HTTP/DHCP/Telnet 与正常链式引导 Linux 全通过。
  - `ZTE ZXHN F7005MV3`（`zte_f7005mv3`：`ZX279133` + SPI-NAND + `3m` + 直连 `MDIO0 RTL8221B@1` 2.5G + 3×1G）：单文件安装器刷写、WebUI Failsafe 恢复、网络与正常引导 Linux 全通过。
  - `Star SG350H`（`zte_sg350h`：`ZX279133` + 256 MiB Kioxia Denali 并行 NAND + `2m-512k` + `MDIO1 GPY211C@7` 2.5G + 3×1G + `mtd-concat`）：单文件安装器刷写、`Reset` 键 / TTL 串口打断、2.5G LAN1 与千兆 LAN2~4 全通、`zwrtip`/WebUI 双槽更新持久化、PSCI Stage-2 捕获与正常引导 Linux 全通过。
  - `ZTE ZXHN G7606V6`（`zte_g7606v6`：`ZX279133` + 256 MiB SkyHigh SPI-NAND + `3m` + `133s` Secure Boot + `ZX279201` + `MDIO0 RTL8221B@1` 2.5G + 3×1G）：TTL 内存试跑、LAN1 2.5G + LAN2~4 1G、`Reset`/TTL 打断、WebUI 双槽 `/uboot-update`（原厂 S1/S2 不动）、原厂 V3.0.5P1N2 `bootm go wps` 链式冷启动、`zwrtip` 持久化与 Linux 7.3.10 引导全通过（#12）。
  - `CMDC HX5-9saLite`（`zte_hx5_9salite`：`ZX279133` + 256 MiB SPI-NAND + `2m-tail` 单尾槽 `0x140000` + 512 KiB Env @ `0x180000` + 配置池自动禁用 + 直连 `MDIO1 RTL8221B@5`）：原厂 Stage-2 延伸至 `0x126660`，运行时与安装器自动识别 `2m-tail`、UDP/Web Failsafe `/uboot-update` 写回校验、重启引导 LEDE/OpenWrt 全通过（#9/#10/#11）。
  - `Skyworth SK-D849L`（`zte_sk_d849l`：`ZX279133` + 256 MiB `W25N02KVZEIR` SPI-NAND + `2m` + **4× 内部 GE PHY `0x0a..0x0d`（MDIO0），无 2.5G 外置 PHY**，`has_ext_lan1=0` / `has_ge_port0=1` / `gephy_led_polar_inv=1`，12 路 GPIO LED，reset(IO0) + WPS(IO23) 键）：单文件安装器双槽刷写（原厂 S1/S2 不动）、冷启内置 GE 网口通信、Web/Telnet 与链式引导原厂 4.19.136 Linux（自动启用 `zxic,zx-spifc` 挂载 15 个动态分区）全通过。
  - `Skyworth SK-D847N`（`zte_sk_d847n`：`ZX279133` + 256 MiB `UM19A1HISW` SPI-NAND + `2m` + 直连 `MDIO1 RTL8221B@5` 2.5G `lan1` + 3×1G `lan2..4`）：社区作者真机双槽写入、断电冷启链式引导原厂系统、Reset/TTL/UDP 打断、`zwrtip` 持久化与 2.5G/1G 全网口热换线 HTTP 验证通过（#20）。

- **🧪 已按同族硬件推演适配并通过编译/宿主仿真，待真机 TTL 内存首测反馈**：
  > **⚠️ 未经实机证实的机器请务必优先由有 TTL 串口的条件按「四、TTL 串口零风险测试教程」执行 `tftpboot 0x89200000` 纯内存测试（0 字节写 Flash）**，确认 Flash 识别、全网口/WebUI 与引导 Linux 均正常后再执行 `--flash`；若已刷入但无法进 Web，按 **「四.5」** 在原厂 U-Boot TTL 读取 `ub_orig_bootcmd` 即可秒级还原。
  - **中兴 ZTE `ZX279133` `3m` 系列（11 款）**：
    - `ZX279201` 架构：`zte_g7615v2`（G7615V2）、`zte_g7715v5`（G7715V5）、`zte_g7611v2`（G7611V2，4×片内千兆 `0x0a..0x0d`）、`zte_g100s_17n3`（G100S-17N3，512 MiB 4K 页 / 256K 块 + 独立 `u-boot-env`，默认锁死 `mtd1` 写操作仅开放 TTL 纯内存测试）
    - 直连 2.5G XMAC0 架构：`zte_f7005tv3`、`zte_f7015mv3`、`zte_f7015tv3`、`zte_f7015uv3b`、`zte_f7615mv3`、`zte_f7615mv30`、`zte_f7615uv3b`
  - **星网锐捷 Star-net `ZX279133` `2m` 系列（2 款，运行时自动识别 `2m-512k`/`2m-128k` 原厂 Env + 双段 RO 空洞保护）**：
    - `zte_sg651h`（SG651H：SPI-NAND + `MDIO1 YT8821@5` 高有效复位 + `ubi-part0/1`）、`zte_sg659hz`（SG659HZ：SPI-NAND + `MDIO1 YT8821@5` C22/C45 低有效复位 + `ubiconcat0..2`）
  - **中国移动 CMCC / CMDC `ZX279133` `2m` 系列（2 款，支持 Denali 并行 NAND / 双 Strap 自适应）**：
    - `zte_fxm6000`（CMCC FXM6000：Denali NAND + `ZX279201` + `MDIO1 YT8821@5`）、`zte_dcmg150`（CMDC DCMG150：Denali NAND + `ZX279201` + `MDIO1 YT8821@5`）
  - **创维 Skyworth `ZX279133` `2m` 系列（5 款，SPI-NAND + 直连 `MDIO1 RTL8221B@5`）**：
    - `zte_d849n_cu`（SK-D849N-CU）、`zte_d849n_cm`（SK-D849N-CM）、`zte_sk_d840l`（SK-D840L）、`zte_sk_d840n`（SK-D840N）、`zte_sk_d841n`（SK-D841N）
  - **`ZX279132` `3m` 系列（4 款，SPI-NAND + 直连 XMAC1 `MDIO0 RTL8221B@1`）**：
    - `zte_g7615`（ZTE G7615 V1）、`zte_g7615a`（ZTE G7615A，`74HC595` 移位寄存器灯板）、`zte_cmdc_hx5_fm1pro`（CMDC HX5-FM1Pro 双 UBI）、`zte_zte_hx5_fm1pro`（ZTE HX5-FM1Pro 单 UBI）
  - **未知单板通用只读探针（2 款，100% 物理写锁死）**：`zte_zx279133_probe`、`zte_zx279132_probe`

欢迎有 TTL 条件的设备先使用 `*_probe` 或正式 `.uimg` 纯内存方式试跑并提交反馈！
