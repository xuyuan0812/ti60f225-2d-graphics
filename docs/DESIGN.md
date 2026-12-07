# 设计与数据通路

## 系统分工

CPU 与图形加速器位于同一 FPGA。CPU 执行手柄输入、UI、固定节拍游戏逻辑、对象管理、碰撞及绘制命令捕获；图形加速器处理像素搬运与混合。DDR3 保存程序、素材、对象、命令和帧缓冲；Flash 保存上电配置和启动载荷。

数据流为：手柄快照 → UI/游戏逻辑 → 场景捕获 → 图形命令队列 → DDR3 绘制 → 完成确认 → 显示翻页。

## 图形接口

APB 寄存器用于命令、状态和显示控制，图形执行器通过 AXI 访问 DDR3。突发访问与内部 FIFO 协调命令、像素和显示数据流。

| 命令 | 操作 |
|---|---|
| 0x01 | Solid Fill |
| 0x02 | Block Copy |
| 0x03 | Color Keying |
| 0x04 | Alpha Blend |
| 0x05 | Color Keying + Alpha Blend |

颜色键以 RGB565 像素比较，匹配像素保留目标背景。Alpha 按 RGB565 的 R、G、B 通道计算：

```text
out = (src × A + dst × (255 − A) + 127) / 255
```

硬件读取目标背景、执行加权运算并写回。RGBA 叠加图层先转换为 RGB565，再按图层顺序混合。CPU 参考使用相同通道公式。

## 双缓冲与队列

两块 640×480 RGB565 帧缓冲的像素区合计 1,228,800 字节。CPU/GPU 绘制后台缓冲，显示 DMA 读取前台缓冲，翻页在显示时序边界完成。

GPU 引用的命令、模型、几何和源图保持有效至完成确认。队列前缀与后续捕获配合，使逻辑和图形任务交叠。Alpha 源图存放于 DDR 区域 `0x02C00000..0x02F00000`，容量 3MiB，环绕复用前完成相关任务。

## 联合混合圆弹

圆弹画布为 16×16，包含 84 个颜色键像素和 172 个着色像素。着色像素统一使用 Alpha=128，圆外背景通过颜色键保留。HW 路径使用命令 0x05，CPU 路径依次执行颜色键比较和通道混合。

该样式用于三个压测场景的额外弹幕，沿用 type0 圆弹的运动与碰撞规则。上下键切换样式时，活动的额外弹幕同步切换外观。

## 程序组织

| 文件或目录 | 作用 |
|---|---|
| software/sources/unit00/main_focus_key0.c | 启动、主循环、输入消抖和性能监测 |
| software/sources/unit04/target_game_render.c | 场景捕获、绘制顺序、HUD与统计 |
| software/sources/unit04/target_global_alpha.inc | 全局实时 Alpha 后端 |
| software/sources/unit04/target_stress_render.inc | 压测对象绘制 |
| software/sources/unit04/target_stress_alpha_orb.inc | 联合混合圆弹源图 |
| software/sources/unit11/src/bitblt_driver.c | 图形寄存器驱动 |
| software/sources/unit11/src/bitblt_job_queue.inc | 任务队列与源数据生命周期 |
| software/sources/unit11/game | UI、关卡、弹幕、激光、碰撞和道具 |
| hardware/fpga/rtl/bitblt_core.v | 像素操作核心 |
| hardware/fpga/rtl/bitblt_apb.v | 图形 APB 接口 |
| hardware/fpga/rtl/ddr3_example_top.v | 系统顶层 |

## 启动与存储

Flash 地址 0 保存 active FPGA 配置与片上 Boot 内容；`0x00380000` 保存 GMI1 头，之后为应用载荷。Boot 等待 DDR3 就绪、校验镜像并将应用搬入 DDR3，随后从 `0x00001000` 进入应用。

![Flash布局](figures/flash_layout.svg)

| 区域 | 字节数 |
|---|---:|
| FPGA配置及Boot | 989,262 |
| 填充间隙 | 2,680,754 |
| GMI1头 | 64 |
| 应用LOAD载荷 | 3,939,908 |
| 镜像跨度 | 7,609,988 |
| Flash剩余空间 | 778,620 |
