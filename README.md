# Sony α7 III · GFX Creative Look

> **Exposure dial experiment · hardware test pending.** The [native trial](docs/gfx-dial.md#session-trial) learns all 19 positions in RAM and can switch between Standard and nine GFX looks during the same session. ARM tests use the original 4.04 cache and ISO functions with simulated switch readings. The [PC Remote test](docs/gfx-dial.md#live-pc-remote-comparison) explains why the selector needs physical readings. The `main` branch preserves working Fn v4.
>
> **曝光补偿转盘实验** [机内试用版](docs/gfx-dial.md#session-trial)可在内存中学习 19 个转盘位置，同次开机即可试用标准和九种 GFX 外观。ARM 测试调用了 4.04 原厂按键缓存和 ISO 读取函数，转盘输入仍为模拟数据，尚待实机验证。主分支保留原有 Fn v4。

**This fork preserves the working Fn v4 source for ILCE-7M3 firmware 4.04.** Select Creative Style in Fn to switch between Standard and nine GFX-inspired looks. Standard turns off the GFX treatment. The original menu and release notes below describe [the upstream project](https://github.com/robinshie/Sony_A7M3).

**本分支保存 Fn v4 创意外观源码。** 在 Fn 的「创意风格」中可以切换九种 GFX 模拟外观，选择「标准」即可关闭 GFX 效果。下方原项目的发布包不含本分支的改动。

| Fn | Look | Fn | Look |
| --- | --- | --- | --- |
| 0 | Standard | 5 | GFX REALA ACE |
| 1 | GFX ETERNA | 6 | GFX Velvia |
| 2 | GFX ETERNA-BB | 7 | GFX ASTIA |
| 3 | GFX Classic Chrome | 8 | GFX PRO Neg.Std |
| 4 | GFX Classic Neg. | 9 | GFX ACROS |

### Scope and verification

The Fn selector has been used on a camera. The offline rebuild from upstream commit `5dc649e` plus this source matched the working module byte for byte with the same private inputs. ARM QEMU exercised preview, both capture colour spaces, Fn selection, adjustment, SD import and deletion, Standard restore and simulated cold boot. Host storage and session tests passed with ASan and UBSan.

- [Colour models](payloads/a7-fl-fuji-models.h) contain the fitted coefficients. [Locale generation](research/fuji_gfx9_generate.py) covers English and Simplified Chinese. The [Fn selector](payloads/a7-fl-cs-hook.c) shares the [Creative Look runtime](payloads/a7-fl-module.c).
- [Offline build and tests](research/fuji_gfx9_build.py) used `--fn-creative-style --preview-cycle-ms 50 --preview-temp-style 4`. They require ARM GCC, QEMU, Clang, a local 4.04 userspace tree and prepared lab inputs including calibration tables, fixture files and locale reports.
- This source archive excludes personal data, camera backups, firmware, generated modules and local deployment changes. Keep private inputs and build outputs in the ignored `.lab/` directory. The inherited installer and release links below do not distribute this version.

---

# Sony A7 III 4.04 菜单实验

针对 Sony α7 III（**ILCE-7M3**）4.04 的中文菜单修改、QEMU 验证和本地 USB 更新工具。示例将「影像质量/影像尺寸」改为「我的相机/固件实验」。这个改动已在一台实机上完成烧录、断电重启、菜单目视确认和 USB 回读。

**当前发布：[v0.01 完整整合版 · FL7 湿版黑白](https://github.com/robinshie/Sony_A7M3/releases/tag/v0.01)。** 新增独立 FL7 高反差黑白 JPEG，以及原有／导入风格各自的「湿版黑白（拍后）」开关，默认关。保留 FL～FL6、独立参数、五点曲线、颗粒／光晕／暗角、同级 SD 导入、删除、动态名称、即时列表和连续切换；仍是同一个完整包，不单独发布 r 版本。

**下载内容：** 整合模块、中英文菜单累计及上一版增量补丁、离线生成器、完整源码、公开配方、说明和校验文件。详见 [本次使用与安装范围](docs/wet-plate-release.md)、[湿版构建与测试](docs/wet-plate-jpeg.md)。依赖匹配的项目加载器、资源和部署前像，不是原厂固件一键直装包。

**验证情况：** 新内核 L/M/S 黑白实拍及 JPEG 核对通过；完整包安装回读通过，原配置未变；用户确认 FL7、黑白开关和重启保留正常。最终重启状态回读因 USB 错误按用户要求暂缓，清单如实标明。拍后处理已验证全画幅 3:2 JPEG L／M／S，RAW、实时黑白、APS-C、16:9 不在本轮范围。锐度范围、清晰度等不能仅凭可保存认定画面生效。

![Sony A7 III 原厂与六套创意外观模拟色卡](docs/images/classic-look-comparison.png)

同一输入色卡、默认调节值，使用整合版预览色表模拟；非真机 JPEG。详细说明见[功能与配色对照](docs/edition-comparison.md)。

| 要做什么 | 从这里开始 |
| --- | --- |
| 使用 Windows／Mac／Linux 中文 GUI 编辑配方、复制 SD 卡、校验完整包；开发分支含实验首装入口 | [跨平台 A7M3 Tool 与小白步骤](tool/README.md) |
| 原厂 4.04 首次安装实验后端、真实激活、Windows USB 与剩余实机验收 | [首次安装候选记录（尚未实机验收）](docs/stock-first-install.md) |
| 在 QEMU 看菜单、调显示和试改标题 | [QEMU 菜单实验](docs/ui.md) |
| 核对整合版、查看更新流程、打开 QEMU 与了解 Sony 官方更新步骤 | [操作步骤与流程图](docs/release-workflow.md) |
| 比较原厂 4.04、当前 v0.01 和 FL1–FL6 整合版 | [功能与配色对照](docs/edition-comparison.md) |
| 查看「复古衣橱」原厂菜单与配方补丁（v3 名称与定位修复已烧录、重启验收通过） | [创意风格实验](docs/creative-style.md) |
| 继续开发完整胶片算法、研究机内图像处理入口 | [算法开发 TODO](TODO.md) |
| 生成 FL 近似实验版 3D LUT、预览照片、快速测试 | [FL 本地算法](docs/fl-look.md) |
| 导出、编辑和预览六风格配方，生成导入候选 | [六风格配方](docs/look-recipes.md) |
| 在真机加载/恢复由 Mac 开关的 FL 近似试用表 | [真机 FL 试用](docs/native-fl.md) |
| 原生「创意外观」菜单、五项 LUT 调节和保存（机身操作与回读已验证） | [机内菜单模块](docs/native-creative-look.md) |
| 复现扩展 Gamma 控制接口的原厂 ARM 测试 | [机内色彩接口研究](docs/color-interface.md) |
| 构建和验证复古衣橱的 RW 图标修复 | [图标修复](docs/style-icons.md) |
| 在本地构建镜像、备份、烧录、回读或恢复 | [真机操作手册](docs/updater.md) |
| 查看测试覆盖范围和官方更新器限制 | [验证记录](docs/validation.md) |
| 研究原厂内核启动和启动图 | [原厂启动实验](boot-lab/README.md) |

本地工具从该相机的原始备份构建 300 MiB 的完整 `/usr` 分区镜像。示例镜像有 **44 字节**不同，真机只写入包含它们的一个 **512 字节扇区**。这不是整机闪存镜像，也不生成 Sony 官方签名的 DAT。镜像构建和 QEMU 菜单实验都可以在不连接相机的情况下完成。

仓库只包含源码、文档和补丁。请从 [Sony 官网](https://www.sony.com/electronics/support/e-mount-body-ilce-7-series/ilce-7m3/downloads) 获取原始 4.04，所需的固件、字体和图标均从本地副本读取。请把相机设置备份、分区镜像、虚拟机、编译产物和日志放在忽略目录 `.lab/`，不要提交到 GitHub。

项目源码采用 [MIT 许可证](LICENSE)。对 QEMU 的 [机器补丁](boot-lab/a7m3-qemu.patch) 和 [Cocoa 补丁](boot-lab/cocoa-retina-fit.patch) 分别遵循其上游文件的 [GPL-2.0-or-later](licenses/GPL-2.0.txt) 和 [MIT 条款](licenses/QEMU-Cocoa.txt)。
