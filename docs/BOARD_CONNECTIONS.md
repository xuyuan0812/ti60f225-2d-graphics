# 硬件连接

适配板卡为 Ti60F225 DemoBoard V4。配套原始资料保存在本目录下：

- [板卡原理图，20261012版](hardware/BOARD_SCHEMATIC_V4.pdf)
- [板卡装配图](hardware/BOARD_ASSEMBLY_V4.pdf)
- [QSE转2.54mm排针子卡原理图与照片](hardware/QSE_HEADER_ADAPTER.pdf)

下文页码采用PDF阅读器显示的页序号；主板原理图图框中的Sheet编号比PDF页序号小1。

## 外部设备

| 设备 | 板上接口与用途 |
|---|---|
| 供电 | 开发板电源输入，使用该板配套供电规格 |
| 显示器 | U17，标注TX的HDMI输出，接支持640×480约60Hz的显示设备 |
| PS2手柄或接收器 | J7扩展座，经QSE转排针子卡J28按下表连接 |
| KEY0、KEY1 | 板载SW0(KEY0)、SW1(KEY1)，低电平按下，软件消抖后识别单次按键 |
| 电脑与下载器 | U4 Type-C接口接板载U5 FT4232HL；使用channel 1/B连接FPGA JTAG |

原理图PDF第4页给出U4与U5下载连接，BDBUS0..3依次接TCK、TDI、TDO、TMS。Programmer选择实际FT4232H板卡，本工程OpenOCD配置为channel 1。

完整Flash镜像使用 `SPI Active using JTAG Bridge`。独立SPI下载使用外部下载器连接板上J6，信号及参考电压按主板原理图PDF第9页配置。驱动安装和目标接口按实际下载器及Efinity Programmer设置执行。

U17输出和U15输入的位置见装配图；主板原理图PDF第12页为输入，第13页为输出。插接时按 **U17／TX** 丝印识别。SW0、SW1位于装配图左侧按键列上部，对应关系见原理图PDF第6页及第8页。

## PS2扩展连接

J7为QSE-020-01-X-D-A板对板扩展座，位于装配图右上方。使用配套QSE转排针子卡时，J26与J28按相同脚号连接，板卡J7的信号引出到J28。

| 接收器信号 | 工程信号 | FPGA I/O | 板卡J7脚号 | 子卡J28脚号 |
|---|---|---|---:|---:|
| CLK | ps2_clk | GPIOL_09 | 34 | 34 |
| CMD | ps2_cmd | GPIOL_04 | 37 | 37 |
| DAT | ps2_dat | GPIOL_10 | 38 | 38 |
| ATT／SEL | ps2_att | GPIOL_06 | 39 | 39 |
| GND | 公共地 | GND | 35或36 | 35或36 |
| 3.3V电源 | VCC_3V3 | 电源 | 1 | 1 |
| 5V电源 | VCC_5V | 电源 | 3 | 3 |

信号映射依据原理图PDF第11页与子卡原理图第1页。PS2信号使用3.3V LVCMOS；接收器电源按该接收器标注选择表中的对应电源脚，公共地相连。

子卡方向按随附照片识别：印有易灵思／ELIESTEK标志的一面朝向自己，J28位于上方，左侧三角标对应1脚；靠标志的一排从左到右为1、3、…、39，靠板边的一排为2、4、…、40。主板J7的1／2脚在装配图上端，39／40脚在下端。连接时以子卡丝印脚号和随附原理图核对。

## 工程信号与FPGA I/O位置

GPIO名称为Efinity接口规划位置。引脚约束入口为 [ddr_demo_ti60.peri.xml](../hardware/fpga/par/ddr_demo_ti60/ddr_demo_ti60.peri.xml)。

| 功能 | 工程信号 | FPGA I/O位置 | 方向／电气设置 |
|---|---|---|---|
| PS2数据 | ps2_dat | GPIOL_10 | 输入，3.3V LVCMOS |
| PS2命令 | ps2_cmd | GPIOL_04 | 输出，3.3V LVCMOS |
| PS2选择 | ps2_att | GPIOL_06 | 输出，3.3V LVCMOS |
| PS2时钟 | ps2_clk | GPIOL_09 | 输出，3.3V LVCMOS |
| KEY0／SW0 | soc_gpio[0] | GPIOL_07 | 输入，低有效，3.3V LVCMOS |
| KEY1／SW1 | soc_gpio[1] | GPIOR_22 | 输入，低有效，3.3V LVCMOS |
| 视频时钟差分对 | tmds_clk | GPIOR_PN_10 | LVDS串行输出 |
| 视频数据0差分对 | tmds_data0 | GPIOR_PN_13 | LVDS串行输出 |
| 视频数据1差分对 | tmds_data1 | GPIOR_PN_11 | LVDS串行输出 |
| 视频数据2差分对 | tmds_data2 | GPIOR_PN_12 | LVDS串行输出 |
| 板上参考时钟 | clk_25m | GPIOL_P_08 | 输入，25MHz，1.8V LVCMOS |
| UART RX | system_uart_0_io_rxd | GPIOL_02 | 输入，3.3V LVCMOS |
| UART TX | system_uart_0_io_txd | GPIOR_28 | 输出，3.3V LVCMOS |
| Flash SPI时钟 | system_spi_0_io_sclk_write | GPIOL_N_01 | 输出，1.8V LVCMOS |
| Flash SPI片选 | system_spi_0_io_ss | GPIOL_P_01 | 输出，1.8V LVCMOS |
| Flash SPI数据0 | system_spi_0_io_data_0 | GPIOL_P_03 | 双向，1.8V LVCMOS |
| Flash SPI数据1 | system_spi_0_io_data_1 | GPIOL_N_03 | 双向，1.8V LVCMOS |

视频差分对经板上视频连接电路接HDMI插座。DDR3和Flash使用板上已有连线，电气和管脚配置保存在同一peri工程中。

## 调试连接

当前CPU调试通过FPGA的 `JTAG_USER1` 接入SoC，顶层连接为 `jtag_inst1_*`。`tools/openocd.cfg` 选择FT4232H channel 1、VexRiscv目标及配套 `cpu0.yaml`。

peri工程另外保留 `io_jtag_tck`／`tdi`／`tdo`／`tms`，对应GPIOR_15／GPIOR_12／GPIOR_16／GPIOR_19。当前加载流程使用上述JTAG_USER1连接。完成应用加载后，`Load-Menu.ps1` 自动结束本次OpenOCD；随后可在Programmer执行Flash烧录。
