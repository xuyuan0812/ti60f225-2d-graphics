# Ti60F225 2D Graphics

基于 Efinix Titanium Ti60F225 的二维图形加速与弹幕交互系统。FPGA 内集成 RISC-V CPU、图形加速器、DDR3 访问和视频输出，提供精灵性能对照、Alpha/颜色键展示、可调负荷压测和手柄操作的完整游戏。

A Ti60F225 FPGA system combining a RISC-V CPU, a 2D graphics accelerator, DDR3 framebuffers and interactive demos. The current release is **app165 / R8, hardware 080**.

![系统结构](docs/figures/system_block.svg)

![Alpha与颜色键实机展示](docs/images/alpha-colorkey.jpg)

Alpha与颜色键展示的留存实拍；画面上的任务计数对应拍摄时运行状态。

## 功能

| 演示入口 | 内容 |
|---|---|
| BASIC DEMO | 32 / 64 / 128 / 256个运动精灵，CPU/HW对照 |
| BITBLT TEST | Solid Fill、Block Copy、Fill And Copy；CPU16、CPU OPT、HW结果分别记录 |
| ALPHA COLORPLAY | 颜色键、Alpha 0 / 128 / 255及联合操作 |
| ALPHA SHOWCASE | 棋盘背景上的去背与渐透明飞机 |
| MAIN 1 STRESS / BOSS STRESS | 关卡场景、无敌自机、最高256架额外敌机 |
| PURE STRESS | 最高384架额外敌机，多种弹幕外观 |
| ORB A128 KEY | 压测专用16×16圆弹，Alpha=128、颜色键=0xF81F |
| 游戏 | 主线、Extra、Last Word，无敌护罩与可选弹幕尺寸统计 |

CPU负责输入、逻辑和绘制命令；图形硬件执行填充、拷贝、颜色键和Alpha混合。游戏与压测中的KEY0切换全局实时Alpha CPU/HW后端，默认HW。两条路径采用相同混合公式，执行情况通过任务数、CPU混合像素数和耗时观察。

## 硬件配置

| 项目 | 配置 |
|---|---|
| 开发板 | Ti60F225 DemoBoard V4 |
| CPU | RV32IMFDC，CPU/FPU 250MHz |
| 图形与控制域 | 100MHz |
| DDR3 | x16，物理时钟400MHz |
| 画面 | 640×480 RGB565，视频输出约60Hz |
| Flash | 8MiB |
| 操作 | PS2手柄、板载KEY0与KEY1 |

接线、引脚和下载接口见[硬件连接](docs/BOARD_CONNECTIONS.md)。

## 下载与运行

从[版本发布页](https://github.com/xuyuan0812/ti60f225-2d-graphics/releases/tag/app165-r8)选择：

- `firmware-app165-r8.zip`：匹配的应用ELF、FPGA配置与Flash镜像。
- `ti60f225-2d-graphics-app165-r8.zip`：源码、说明和匹配固件的完整工程。
- `SHA256SUMS.txt`：发布附件校验值。

Git源码目录保留构建输入；预编译固件通过上述附件下载。使用Git克隆时，将运行包解压至仓库根目录，使`firmware/application.elf`等文件就位。完整工程ZIP解压后可直接按以下步骤使用。

### JTAG运行

安装Efinity 2026.1 Programmer、Efinity RISC-V IDE及板卡接口驱动。从工程根目录执行：

1. 在Programmer中以JTAG加载`firmware/fpga_cpu250.bit`。
2. 在PowerShell设置IDE目录并加载应用：

```powershell
$env:RISCV_IDE_HOME = (Resolve-Path (Read-Host 'Efinity RISC-V IDE directory')).Path
powershell -ExecutionPolicy Bypass -File tools/Load-Menu.ps1
```

加载完成后CPU持续运行。方向键选择、X确认、O返回；START进入游戏或压测暂停菜单。完整操作见[操作方法](docs/USER_GUIDE.md)。

### Flash部署

关闭调试连接，在Programmer选择`firmware/flash/flash_image.hex`，使用 **SPI Active using JTAG Bridge**，启用 **Auto configure JTAG Bridge Image**，起始地址设为`0`，执行擦除、写入与校验。

Flash镜像地址跨度为 **7,609,988字节（7.257450MiB）**，8MiB容量下尾部余量778,620字节。HEX采用逐字节ASCII文本格式，文件大小与写入Flash的地址跨度分别记录。Boot配对、重组和断电启动验收见[构建与烧录](docs/BUILD.md)。

## 从源码构建

环境为Python3、Efinity 2026.1、RISC-V GCC 13.4.0，应用使用`rv32imfdc_zicsr`和`ilp32d`。从根目录执行：

```powershell
$env:RISCV_IDE_HOME = (Resolve-Path (Read-Host 'Efinity RISC-V IDE directory')).Path
python tools/build_app.py
python tools/build_boot.py
```

输出分别为`build/application/application_rebuilt.elf`和`build/boot/boot_rebuilt.elf`。也可通过`RISCV_GCC`、`--gcc`或PATH指定编译器。加载重建应用时：

```powershell
powershell -ExecutionPolicy Bypass -File tools/Load-Menu.ps1 -Elf build/application/application_rebuilt.elf
```

FPGA工程入口为`hardware/fpga/par/ddr_demo_ti60/ddr_demo_ti60.xml`。采用随源码保存的SoC、网表、RAM输入和约束，保留当前CPU缓存预译码与时钟配置。

## 性能读数

**Render FPS**按实际绘制耗时计算，可超过60；**Present FPS**按实际呈现次数计算；**Logic Hz**表示完成逻辑步的速率。切换Alpha后端、负载或弹幕样式后至少等待2秒再记录；正式CPU/HW对比使用相同场景条件并分别重置场景。

留存BASIC159基准中，256精灵的CPU/HW Render分别为195/225 FPS，Present均为60 FPS。该成绩对应基础精灵负载；其他运算和游戏负载分别记录。具体计时条件、CPU OPT对照、资源和证据版本见[性能与资源](docs/PERFORMANCE.md)。

## 目录

| 目录 | 内容 |
|---|---|
| `hardware/fpga` | RTL、SoC、引脚、时钟、SDC和RAM初始化 |
| `software` | 应用、游戏、图形库、资源、BSP和构建配方 |
| `boot` | Flash启动程序与RAM输入 |
| `tools` | 构建、加载和Flash组合 |
| `firmware` | 运行包获取方法、固件身份和布局 |
| `docs` | 设计、接线、操作、构建、性能和实现报告 |
| `licenses` | 第三方许可原文 |

技术入口：[设计与数据通路](docs/DESIGN.md) · [硬件连接](docs/BOARD_CONNECTIONS.md) · [构建与烧录](docs/BUILD.md) · [操作方法](docs/USER_GUIDE.md) · [性能与资源](docs/PERFORMANCE.md) · [发布说明](docs/RELEASE.md)。

## 许可与来源

项目自有代码按[MIT](LICENSE)许可。第三方代码、供应商IP、游戏行为参考、图形素材和硬件资料适用各自的来源及条款，范围见[第三方说明](THIRD_PARTY_NOTICES.md)和[源码与素材来源](SOURCE_NOTICE.txt)。根MIT许可不替代这些组件的独立条款。
