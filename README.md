<div align="center">

<img src="assets/community/readme-icon.png" width="80" height="80" alt="Magic 视界社区版应用图标">

# Magic 视界社区版

**用大文件夹整理文件，用卡片查看近况，把常用操作放到顶栏和 Dock。**

![Windows 11 x64](https://img.shields.io/badge/Windows_11-x64-2563EB?style=flat-square)
![社区预览](https://img.shields.io/badge/状态-社区预览-334155?style=flat-square)
[![AGPL-3.0-only](https://img.shields.io/badge/License-AGPL--3.0--only-475569?style=flat-square)](LICENSE)

**[下载安装](#下载安装)**　·　[界面预览](#界面预览)　·　[QQ群与反馈](#社区交流与群内测试)　·　[开发说明](#开发说明)

![桌面全景，左侧是不同尺寸的文件夹，右侧可切换宫格和列表，下方是 Dock](docs/showcase/overview.jpg)

社区独立项目，非荣耀官方产品。截图包含测试版界面，功能以所安装的版本为准。

</div>

## 界面预览

### 从桌面直接找到文件

一个项目占一格，还是展开成两列清单？按内容选择文件夹尺寸。文件名较长时切到列表，靠图标辨认时切回宫格。

![横向、纵向、宫格和列表等多种尺寸的大文件夹](docs/showcase/sizes.jpg)

| 调整桌面网格 | 排列文件 |
|:--|:--|
| [![设置桌面图标行数、列数和对齐方向](docs/showcase/layout.jpg)](docs/showcase/layout.jpg) | [![大文件夹排序菜单](docs/showcase/folder-menu.jpg)](docs/showcase/folder-menu.jpg) |
| 修改行列数时，虚线会标出每个图标的位置。 | 按名称、日期、类型或大小排序，也可以手动排列。 |

### 把每天会看的信息放到桌面

在卡片库里挑选待办、电量、录音、倒数日或每日英语。常用的卡片可以留在手边，减少来回切换窗口。

![桌面卡片库，展示待办事项、耗电看板、录音、屏幕使用时长、倒数日、今日英语和每日一言](docs/showcase/library.jpg)

<details>
<summary><b>查看桌面分页、顶栏模块和窗口动效</b></summary>

| 桌面分页 | 顶栏模块 |
|:--|:--|
| [![右键新建和切换桌面页面](docs/showcase/paging.jpg)](docs/showcase/paging.jpg) | [![在顶栏菜单选择电池、网速、截图等模块](docs/showcase/bar.jpg)](docs/showcase/bar.jpg) |
| 在当前页的前后新建页面，分开放置工作和日常项目。 | 右键勾选需要的模块。图中的 AI Dynamic Island 为外部扩展。 |

| 窗口动效 | 桌面快捷操作 |
|:--|:--|
| [![预览窗口收起与展开并调整播放速度](docs/showcase/effects.jpg)](docs/showcase/effects.jpg) | [![录音与荣耀服务中心卡片](docs/showcase/everyday.jpg)](docs/showcase/everyday.jpg) |
| 预览漏斗收拢或均匀缩放，调整播放速度，也可跟随 Windows。 | 右键录音卡片打开保存目录。荣耀服务入口取决于本机已安装的组件。 |

</details>

截图中的壁纸、应用图标和品牌标识仅用于展示实际使用环境，相关权利归各自权利人所有。

## 下载安装

**GitHub 公开预发布 v0.8.2-r3 · Windows 11 x64**

[下载标准离线安装程序](https://github.com/littletaro97-arch/honor-magic-visual-community/releases/download/v0.8.2-r3/MagicCommunity-Setup-0.8.2-r3-x64-unsigned.exe) · [SHA-256 校验清单](https://github.com/littletaro97-arch/honor-magic-visual-community/releases/download/v0.8.2-r3/SHA256SUMS.txt) · [本版说明和已知问题](https://github.com/littletaro97-arch/honor-magic-visual-community/releases/tag/v0.8.2-r3) · [历史版本](https://github.com/littletaro97-arch/honor-magic-visual-community/releases)

安装包为未签名 EXE（125,872,758 字节）。下载后请核对 SHA-256，保存工作并退出旧版，双击安装程序并按向导授权。升级时请沿用原安装目录。已使用更高测试版本的用户无需降级。

本版改进了通知来源识别、顶栏模块放置、录音和桌面搜索。部分全屏窗口的 Win+D 恢复、窗口动效及偶发退回 Windows 桌面的问题仍在排查。遇到异常请记录发生时间和操作。

<details>
<summary>使用旧版本的注意事项</summary>

[旧版 v0.6.7-r1 卸载修复说明](docs/releases/v0.6.7-r1.md)。如遇旧版服务或目录归属检查失败，请记录原版本和报错，不要手动删除系统服务或修改目录权限。

</details>

## 社区交流与群内测试

- **QQ群：`1108281645`**。在 QQ 搜索群号即可申请加入，交流使用体验、反馈问题或参与测试。
- **群内测试版**以群公告和群文件为准。群内版本与 GitHub 公开预发布分开分发，可能有额外的兼容性或稳定性问题。
- **反馈问题**可到 [GitHub Issues](https://github.com/littletaro97-arch/honor-magic-visual-community/issues)，建议附应用版本、Windows 版本和复现步骤。

## 社区共建者

感谢每一位为 Magic 视界社区版探索新方向的开发者。独立分支的开发与自定义实践同样值得认可，不以提交 PR 为前提。

| 社区贡献者 | 贡献方向 |
| :--- | :--- |
| <a href="https://github.com/genmwang3-sudo"><img src="https://avatars.githubusercontent.com/u/279712972?v=4&s=48" width="32" height="32" alt=""> genmwang3-sudo</a> **共同开发者** | 基于社区版独立开发自定义分支，探索界面动效、插件扩展及性能优化。 [查看分支](https://github.com/genmwang3-sudo/honor-magic-visual-community) |
| <a href="https://github.com/sandrone10086-ship-it"><img src="https://avatars.githubusercontent.com/u/372278973?v=4&s=48" width="32" height="32" alt=""> sandrone10086-ship-it</a> **共同开发者** | 提交全屏应用列表、Dock 交互与卡片搜索优化。 [查看 PR #9](https://github.com/littletaro97-arch/honor-magic-visual-community/pull/9) |

此处为社区共建致谢。独立分支由各自作者维护，提交的改动以主线实际合入情况为准。

## 开发说明

Windows 桌面宿主由独立 Win32/.NET 程序实现。仓库中的桌面 Widget 使用 `@seelen-ui/lib` 2.8.4 并复用部分上游样式；相关组件按各自许可使用。自动构建检查与真实 Windows 桌面验收分别记录。

<details>
<summary>查看目录结构与源码构建要求</summary>

| 目录 | 用途 |
| --- | --- |
| src/MagicCommunity | C# 桌面适配器、文件操作、布局、反馈与卡片管理 |
| src/desktop-guard | 原生桌面恢复守护 |
| widgets/desktop | 自定义桌面前端、菜单和卡片宿主 |
| widgets/shared | 共享视觉与交互资源 |
| experiments/native-host-patch | Seelen UI 上游源码与社区修改，含上游许可证 |
| tools | 构建、安装、运行时维护与集成脚本 |
| profiles | 组件配置与资源 |
| examples | 声明式卡片示例 |
| resources | 动画、卡片数据和界面资源 |

### 从源码构建

构建入口为 `tools/build-preview.ps1`，桌面 Widget 由 `widgets/desktop/build.mjs` 构建，主程序项目为 `src/MagicCommunity/MagicCommunity.csproj`。Widget 依赖及锁定版本记录在 `experiments/p0/seelen-widget/package-lock.json`。

构建需要 Windows x64、Node.js、.NET 10 SDK；独立原生后台构建还需要 Visual Studio C++ 工具链与 Rust 工具链。SDK、工具缓存、构建产物和用户运行数据不包含在源码仓库中。发行包的自动构建检查不等同于真实桌面或多屏验收。

</details>

## 许可证

项目原创软件代码采用 **GNU Affero General Public License v3.0-only（AGPL-3.0-only）**，许可全文见根目录 [`LICENSE`](LICENSE)。此许可不覆盖带有独立许可或权利声明的第三方组件、HONOR 素材、商标和其他品牌资产；具体范围见 [`NOTICE.md`](NOTICE.md) 与 [`THIRD-PARTY-NOTICES.md`](THIRD-PARTY-NOTICES.md)。HONOR 素材依项目负责人确认取得的单独再分发授权提供，不因项目源代码许可而改变权利归属。
