# 第三方组件与许可范围

根目录MIT许可适用于项目作者有权授权的自有代码和文档。已有第三方版权、许可、免责声明和工具生成标记继续适用，均随相应文件保留。

| 组件 | 文件或位置 | 来源与条款 |
|---|---|---|
| Efinix / SaxonSoc BSP | `software/sources/unit06/d03/d01/cpu/d00/vendor/` | 原文件声明；汇总原文见[许可](licenses/BSP_LICENSE.MD)，其中保留SaxonSoc MIT与Efinix声明 |
| printf | `software/sources/unit06/d03/d01/cpu/d00/vendor/print_full.h` | mpaland printf，文件内MIT原文及来源链接 |
| 数学核 | `software/sources/unit11/src/target_kernel_pair.h` | Newlib正弦/余弦核，文件内Sun Microsystems许可；Newlib/libm同时由所用工具链提供 |
| SoC与FIFO生成文件 | `hardware/fpga/par/ddr_demo_ti60/ip/soc/`及`rtl/common/` | Efinix IP生成物，保留Efinix声明，适用相关供应商IP条款 |
| DDR3及参考模块 | `hardware/fpga/rtl/ddr3_controller/`等 | 保留Elitestek原始声明，按相关板卡/IP发行条款使用 |
| 视频参考 | `hardware/fpga/rtl/hdmi/` | 保留原文件作者、Xilinx/Bob Feng及其他来源声明 |
| 游戏与关卡参考 | `software/sources/unit11/game/` | 沿用前序C1/T93工程的适配与行为参考；相关定位及数值重建注释保留 |
| 图形数据 | `software/sources/unit11/src/target_game_art.c`、`target_type10_art.inc`、`software/assets/` | 由项目替代素材、提供的参考图及派生数据组成，来源见[SOURCE_NOTICE](SOURCE_NOTICE.txt) |
| 联合圆弹 | `software/sources/unit04/target_stress_alpha_orb.inc` | 项目几何和颜色计算产生的16×16数据 |
| 板卡原始PDF | `docs/hardware/` | 原理图、装配和子卡资料保留原始版本标识，适用原发行方条款 |

源文件与包含相应组件的BIT、ELF、Flash镜像共同构成发布内容。根目录MIT许可不重新授权供应商IP、第三方素材或原始板卡资料。

项目沿革：当前公开整理基于app165/R8和硬件080；此前的集成工作保留在[历史项目](https://github.com/xuyuan0812/ti60f225-bitblt)。该历史仓库的访问权限由其所有者管理。

供应商资料：[Efinix Support Center](https://www.efinixinc.com/support/) · [Elitestek](https://www.elitestek.com/)。
