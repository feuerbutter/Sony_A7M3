# Sony α7 III · GFX Creative Look

> **Exposure dial + smooth Live View update (v9) · hardware test pending for v9.** The [native dial](docs/gfx-dial.md) works on a physical ILCE-7M3 using a calibrated 19-position profile (with optional `--hide-menu-entry` so looks are controlled via Creative Style in `Fn` and the exposure dial, starting from cold boot). This branch also adds two v9 fixes awaiting camera confirmation: a single-frame `SetColorDepth` (`0x3100:0x76aa`, RED `0 -> +1 -> 0`) 3DLUT refresh replacing the `@M00B #38` style bounce to eliminate transition flashing, and direct `ACT_IconColorMode` vtable hooking (slots `0, 1, 31, 61, 80`) to keep the Live View Creative Style badge in sync without `@M00B #40`. The previous Fn v4 source remains available at commit `3760db9`.
>
> **曝光补偿转盘与无闪实时取景更新（v9）· v9 待实机验收。** [机内转盘](docs/gfx-dial.md)已在一台 ILCE-7M3 上通过校准的 19 档配置实机验证（支持可选 `--hide-menu-entry`，冷启动即生效，统一通过 `Fn` 创意风格与曝光补偿转盘切换）。本分支新增两项待实机确认的 v9 修复：使用单帧 `SetColorDepth`（`0x3100:0x76aa`，红通道 `0 -> +1 -> 0`）触发 3DLUT 刷新，替代 `@M00B #38` 临时风格跳变以消除切换闪烁；直接挂钩 `ACT_IconColorMode` 虚表（槽位 `0, 1, 31, 61, 80`）同步实时取景创意风格图标。原有 Fn v4 源码保留于提交 `3760db9`。

**This fork tracks the ILCE-7M3 firmware 4.04 GFX Creative Look source.** Select Creative Style in Fn (or turn the calibrated exposure compensation dial in manual stills with fixed ISO) to switch between Standard and nine GFX-inspired looks. Standard turns off the GFX treatment. The original menu and release notes below describe [the upstream project](https://github.com/robinshie/Sony_A7M3).

**本分支保存 ILCE-7M3 4.04 创意外观源码。** 在 Fn 的「创意风格」中（或在固定 ISO 的 M 档静态拍摄下旋转已校准的曝光补偿转盘）可以切换九种 GFX 模拟外观，选择「标准」即可关闭 GFX 效果。下方原项目的发布包不含本分支的改动。

| Fn | Look | Fn | Look |
| --- | --- | --- | --- |
| 0 | Standard | 5 | GFX REALA ACE |
| 1 | GFX ETERNA | 6 | GFX Velvia |
| 2 | GFX ETERNA-BB | 7 | GFX ASTIA |
| 3 | GFX Classic Chrome | 8 | GFX PRO Neg.Std |
| 4 | GFX Classic Neg. | 9 | GFX ACROS |

### Scope and verification

The Fn selector (v4) and calibrated exposure compensation dial with Fn 2-letter labels (v7/v8) have been tested on a camera. For v9, ARM QEMU exercised preview, both capture colour spaces, Fn selection, `ACT_IconColorMode` vtable tracking and direct GFX/Standard/EVF/Info badge refresh (including Style Box `0x01070762` isolation), simulated cold boot, and the calibrated dial reader/selector. Host storage, session, dial parser, and `SetColorDepth` refresh-cycle tests passed with ASan and UBSan, and all 16 pinned prologues matched the 4.04 `viewUnified2.so`, `libObj.so`, and `libMWF.so` binaries.

- [Colour models](payloads/a7-fl-fuji-models.h) contain the fitted coefficients. [Locale generation](research/fuji_gfx9_generate.py) covers English and Simplified Chinese. The [Fn selector & Live View badge hook](payloads/a7-fl-cs-hook.c), [zero-flash `SetColorDepth` refresh](payloads/a7-fl-preview-cycle.c), and [dial service](payloads/a7-fl-dial-service.c) share the [Creative Look runtime](payloads/a7-fl-module.c). [Bootstrap](payloads/a7-fl-bootstrap.c) permits `/usr/lib/libMWF.so` address checks alongside `libObj.so`.
- [Offline build and tests](research/fuji_gfx9_build.py) support `--fn-creative-style`, `--hide-menu-entry`, `--preview-cycle-ms 50`, and one dial option (`--gfx-dial`, `--gfx-dial-observe`, `--gfx-dial-trial`, or `--gfx-dial-trace PATH`). They require ARM GCC, QEMU, Clang, a local 4.04 userspace tree and prepared lab inputs including calibration tables, fixture files and locale reports.
- This source archive excludes personal data, camera backups, dial traces, firmware, generated modules and local deployment changes. Keep private inputs and build outputs in the ignored `.lab/` directory. The inherited installer and release links below do not distribute this version.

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
