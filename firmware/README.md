# 预编译固件

发布版本：app165 / R8，硬件080，CPU/FPU250MHz、GPU/core100MHz、DDR400MHz。

下载同版本的[firmware-app165-r8.zip](https://github.com/xuyuan0812/ti60f225-2d-graphics/releases/download/app165-r8/firmware-app165-r8.zip)，在仓库根目录解压。目录关系为：

```text
firmware/
  application.elf
  fpga_cpu250.bit
  flash/
    boot_flash8m.elf
    fpga_active.hex
    flash_image.hex
    FLASH_LAYOUT.json
```

`FLASH_LAYOUT.json`保留应用、Boot、JTAG配置、active配置及Flash镜像的身份。下载文件校验值位于同一Release的`SHA256SUMS.txt`。源码文件清单与预编译固件清单分别校验；完整迁移包包含两者。

运行包的`firmware/licenses/`保存自有代码MIT、BSP、printf、数学核及视频/硬件原始告示。分发固件时随固件保留这些文件，具体组件范围见其中的`SOURCE_NOTICE.txt`。

应用ELF SHA256：`e9ccf56db63ecf453cbeaf02eb1c68d541edb693c8e5685a7090ca2e10e83445`。

JTAG配置SHA256：`ee189d405722937687cbf5fcd79d048718d3fc76ccf3c67fe6bc44e0118020cc`。

完整Flash HEX SHA256：`9ac6b008c63f68334b70f80918f1a7f46b88613a1a52ab4a551bee7dd7528b3c`。

构建和使用方式见[构建与烧录](../docs/BUILD.md)。
