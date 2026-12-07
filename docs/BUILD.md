# 构建与烧录

## 环境

- Efinity 2026.1，目标器件 Ti60F225，Timing Model I3。
- Efinity RISC-V GCC 13.4.0，应用 ISA 为 rv32imfdc_zicsr，ABI 为 ilp32d。
- Python 3、PowerShell、FT4232H 对应接口驱动。

所有入口均以工程根目录为基准。建议解压到短英文路径。显示、手柄、按键和下载接口见 [硬件连接](BOARD_CONNECTIONS.md)。

Git源码仓库将预编译固件放在版本Release中。执行本页默认JTAG加载或Flash重组前，先将[运行包](../firmware/README.md)解压至根目录，补齐`firmware/`中的ELF、BIT、active配置及完整Flash HEX。使用完整工程ZIP时，这些文件已随包提供。应用与Boot源码编译可直接执行下列命令。

## 应用与Boot

```powershell
$env:RISCV_IDE_HOME = (Resolve-Path (Read-Host 'Efinity RISC-V IDE directory')).Path
python tools/build_app.py
python tools/build_boot.py
```

也可通过 RISCV_GCC 环境变量或 --gcc 参数指定编译器。应用输出 `build/application/application_rebuilt.elf`，Boot输出 `build/boot/boot_rebuilt.elf`。应用使用119项构建命令，Boot使用4项；编译参数及有效头文件搜索路径保存在各自的 BUILD_COMMANDS.json。

`software/sources/unitXX` 为编译单元组织，包含顺序由配方指定。`unit09/runner/inputs` 保存构建使用的接口头文件。

## 路径约定

| 入口 | 工程内路径 | 本机工具位置 |
|---|---|---|
| FPGA综合 | 工程XML中的RTL、SDC及接口配置使用相对引用 | 在本机Efinity 2026.1中打开工程XML |
| 应用／Boot构建 | 脚本从自身位置确定工程根目录，构建配方使用ROOT、BOOT和OUT占位符 | RISCV_IDE_HOME、RISCV_GCC、--gcc或PATH |
| JTAG应用加载 | 默认ELF、OpenOCD配置和cpu0.yaml按脚本所在工程定位 | RISCV_IDE_HOME、-OpenOcd、-Gdb或PATH |
| Flash组合 | 默认配置、Boot与应用从工程根目录定位 | Python 3及随包脚本 |

文档中的命令从工程根目录执行。显式提供的相对参数（如 `-Elf`、`--app` 和 `--out`）按命令所在工作目录解析。工具安装位置按本机环境设置，工程目录可整体移动。

## FPGA

在 Efinity 中打开 `hardware/fpga/par/ddr_demo_ti60/ddr_demo_ti60.xml`，执行综合、布局布线和配置生成。顶层为 ddr3_example_top，约束入口为该工程的 `sdc/ddr3.sdc`。

工程提供生成后的 `ip/soc/soc.v`、配套网表和 RAM 初始化。使用这些文件进行综合，可保留CPU缓存路选择预译码及现有时钟设置。CPU/FPU周期4ns，core为100MHz，DDR物理时钟400MHz。

八个 `EfxSapphireSoc.v_toplevel_system_ramA_logic_ram_symbolN.bin` 为逐行二进制文本，参与JTAG启动RAM初始化。

### 两种启动路径

| 部署方式 | 配置与应用加载过程 |
|---|---|
| JTAG调试运行 | Programmer加载`firmware/fpga_cpu250.bit`；`tools/Load-Menu.ps1`通过GDB将应用ELF的LOAD段写入DDR，设置PC为`0x00001000`并恢复运行。工程中的八条RAM初始化lane用于这一配置的启动路径。 |
| Flash自主启动 | FPGA上电读取Flash地址0处的active配置；其中的4KiB片上Boot从`0xF9000000`执行，等待DDR就绪，读取Flash的GMI1应用镜像，校验头部与完整载荷CRC32，装载应用后跳转至`0x00001000`。 |

GMI1头位于Flash地址`0x00380000`，长度64B，应用载荷从`0x00380040`开始。Flash中的active配置包含实际Flash Boot；JTAG工程RAM和Flash Boot RAM分别服务上述加载过程，按各自路径核对初始化内容。


## JTAG加载

1. 在 Programmer 中选择 JTAG，加载 `firmware/fpga_cpu250.bit`。
2. 从根目录执行 `tools/Load-Menu.ps1`，加载 `firmware/application.elf`。

```powershell
powershell -ExecutionPolicy Bypass -File tools/Load-Menu.ps1
```

脚本支持 `-Elf`、`-OpenOcd` 和 `-Gdb` 参数。默认加载随包的 `firmware/application.elf`；加载新编译的应用时执行：

```powershell
powershell -ExecutionPolicy Bypass -File tools/Load-Menu.ps1 -Elf build/application/application_rebuilt.elf
```

`-Elf` 相对路径按当前工作目录解析。脚本先检查3333端口，再启动本工程配置的OpenOCD，并核对监听进程PID。端口已有服务时提示退出，由使用者关闭原调试会话后再执行。加载结束或报错时，脚本自动结束本次启动的OpenOCD并释放USB接口；成功加载后CPU持续运行，手柄控制菜单和游戏。日志位于 `runtime/openocd.stdout.log`、`runtime/openocd.stderr.log`。

## Flash烧录

1. 关闭 OpenOCD 和 IDE 调试连接，释放 JTAG 接口。
2. 在 Programmer 中刷新 USB Target 并选择实际 FT4232H 板卡。
3. 运行随包版本时选择 `firmware/flash/flash_image.hex`；运行重组版本时选择 `build/flash/flash_image.hex`。
4. 选择 `SPI Active using JTAG Bridge`，启用 `Auto configure JTAG Bridge Image`。
5. Starting Flash Address设为0，启用擦除和写后校验，执行Program Flash。

本板FT4232H接口1（channel 1/B）连接FPGA JTAG。随包镜像采用上述JTAG Bridge流程；使用外部SPI下载器时连接板上J6，针脚及参考电压见 [硬件连接](BOARD_CONNECTIONS.md) 中的板卡原理图。驱动安装按板卡及Efinix说明选择对应接口。

完整镜像跨度7,609,988B，Flash容量8,388,608B，尾部空间778,620B。随包HEX为Programmer使用的Efinity逐字节ASCII格式。组合工具可在 `build/flash` 生成相同地址内容的BIN。

### 断电启动验收

1. 记录包内`VERSION.json`的应用与硬件版本，以及`firmware/flash/FLASH_LAYOUT.json`中的应用ELF、Boot ELF、active配置解码字节和完整Flash HEX的SHA256。重组镜像采用本次组合输出的对应身份。
2. 按上述流程擦除、写入Flash并执行写后校验，保存Programmer操作日志或结果截图，随后关闭调试连接。
3. 关闭并移除板卡的全部供电，包括可能供电的USB连接。确认电源指示灯熄灭后，重新接入供电、显示器和手柄；本轮保持调试器脱机，由Flash完成自主启动。
4. 记录从重新供电到菜单出现的时间，检查方向、确认及返回操作；进入BASIC DEMO和压测的ORB A128 KEY场景，检查画面和输入响应。
5. 保存上电至菜单的连续视频或照片及操作记录，注明板卡、镜像身份、测试时间和启动结果。按键复位、重新加载JTAG和完整断电上电分别注明操作方式。

镜像生成校验记录覆盖文件身份、布局、CRC和容量；断电启动记录覆盖本次板卡上电后的实际启动过程。启动结论与对应的镜像身份和板测记录一同保存。

## 重组Flash

采用重建应用时运行：

```powershell
python tools/prepare_flash.py --app build/application/application_rebuilt.elf
```

输出 `flash_image.hex`、`flash_image.bin` 及 `application_gmi1.bin` 位于 `build/flash`。随后按前述Flash烧录步骤，选择 **`build/flash/flash_image.hex`**，起始地址设为0，执行擦除、写入和校验。`firmware/flash` 保存交付时的HEX镜像，`build/flash` 保存本次组合结果。

随包active配置为 `firmware/flash/fpga_active.hex`，对应Boot为 `firmware/flash/boot_flash8m.elf`。组合工具校验配置头的Titanium／Ti60F225／active／SPI x1／24位地址设置，并按 `firmware/flash/FLASH_LAYOUT.json` 校验active配置解码字节和Boot ELF的SHA256配对。应用按入口、LOAD段非空载荷、载荷与内存范围以及8MiB容量进行校验。

### 更新Boot和FPGA配置

1. 执行 `python tools/build_boot.py`，再执行 `python tools/prepare_boot_ram.py`，生成 `build/boot/ram/boot_ram_4096.bin` 和八条512B lane。
2. 在对应FPGA实现中更新 `u_sapphire_soc/u_EfxSapphireSoc/system_ramA_logic/ram_symbol0..7`，以active SPI x1、24位地址生成新配置，将Efinity逐字节HEX保存为 `build/fpga/fpga_active.hex`。
3. 根据这次RAM更新和配置生成记录，建立配置与Boot的配对清单：

```powershell
python -c "import hashlib,json,pathlib; p=pathlib.Path; c=bytes.fromhex(p('build/fpga/fpga_active.hex').read_text('ascii')); b=p('build/boot/boot_rebuilt.elf').read_bytes(); p('build/fpga/BOOT_PAIRING.json').write_text(json.dumps({'active_config_decoded_sha256':hashlib.sha256(c).hexdigest(),'boot_elf_sha256':hashlib.sha256(b).hexdigest()},indent=2),encoding='utf-8')"
python tools/prepare_flash.py --app build/application/application_rebuilt.elf --fpga build/fpga/fpga_active.hex --boot build/boot/boot_rebuilt.elf --pairing build/fpga/BOOT_PAIRING.json
```

配对清单将本次配置生成与Boot产物绑定；Boot RAM写入对应关系依据步骤2的Efinity实现记录。生成结果位于 `build/flash`，按前述步骤选择该目录的 `flash_image.hex` 烧录。

随包配对身份见`FLASH_LAYOUT.json`的`boot_elf_sha256`和`active_config_decoded_sha256`。每次更新Boot时，将Boot ELF、`prepare_boot_ram.py`生成的八条lane、Efinity中`ram_symbol0..7`的RAM替换记录、active配置输出和`BOOT_PAIRING.json`保存为同一轮构建记录。SHA256清单标识所采用的产物，RAM替换及配置生成记录说明哪份Boot被写入该配置。断电启动另按上述验收流程记录。


## 校验

FILES.sha256记录当前源码归档的文件身份。Flash头和载荷采用CRC32，入口为0x00001000。R8留存记录中，应用和Boot经独立目录重建，加载内容与固件一致，HEX/BIN内容及Flash地址边界已校验。本次独立仓库迁移另记录源码身份、运行包组合、Flash重组及Boot RAM生成检查，结果见对应发布说明。

Efinix Programmer手册：https://www.efinixinc.com/docs/efinity-pgm-v4.1.pdf
