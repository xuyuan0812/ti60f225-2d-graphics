# app165 / R8

本次发布将Ti60F225二维图形与弹幕系统整理为独立源码树。应用、RTL、生成SoC、RAM输入和固件沿用app165/R8；构建组织保持原样，整理内容为文档、许可范围、Git规则和下载包。

## 固件身份

| 项目 | 值 |
|---|---|
| 应用 / 整理修订 | app165 / R8 |
| 硬件 / 器件 | 080 / Ti60F225 I3 |
| CPU / GPU / DDR物理时钟 | 250 / 100 / 400MHz |
| 应用入口 | `0x00001000` |
| Boot RAM | `0xF9000000`，4KiB |
| Flash GMI1头 / 载荷 | `0x00380000` / `0x00380040` |
| Flash镜像跨度 / 容量 | 7,609,988 / 8,388,608B |
| 镜像尾部余量 | 778,620B |
| 静态区至栈边界 | 4,112B |

完整身份见[VERSION.json](../VERSION.json)和[FLASH_LAYOUT.json](../firmware/flash/FLASH_LAYOUT.json)。

## 构建与证据

R8留存记录包含119项应用与4项Boot构建、异目录重建、固件和镜像校验。基础精灵基准BASIC159、原生矩形基准NATIVE161、app164混合器诊断和app165联合圆弹检查分别保留原版本范围，详见[性能与资源](PERFORMANCE.md)。

本次独立仓库迁移的验证结果另以实际发布记录为准。留存实现报告使用随源码的SDC；它们描述对应硬件080实现。Flash镜像的离线检查与断电启动验收分别记录。

## 下载包

- `firmware-app165-r8.zip`：从`firmware/`开始的匹配固件目录，在源码根目录解压。
- `ti60f225-2d-graphics-app165-r8.zip`：顶层为`ti60f225-2d-graphics/`，包含源码、技术资料及匹配固件。
- `SHA256SUMS.txt`：每个附件的SHA256。

开发时使用[构建入口](BUILD.md)。团队自有代码MIT与第三方原始条款的作用范围见[第三方说明](../THIRD_PARTY_NOTICES.md)。
