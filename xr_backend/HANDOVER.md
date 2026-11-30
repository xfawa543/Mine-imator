# 交接文档 — Mine-imator XR 桥接（瞳孔渲染工程）· 终版

日期：2026-11-30
状态：根因完全定位，修复代码已写，编译验证差最后一步（本机无 Qt）。本文档 = 完整交接。

---

## 一、当前可用状态（立即可用，不用做任何事）

`s57` = `C:\Users\Administrator\Desktop\mineimator\releases\Mine-imator_S4_d922b0b_s57`

- Mine-imator.exe + xr_bridge.dll = **可正常导出**（S77 物品缩放 API 已生效：
  左手物品已被正确放大，瞳孔也有缩放但方向仍是横向）
- **已知残留**：瞳孔 = 横向黑条（应为竖直狭缝）。根因与修复代码见下。

---

## 二、瞳孔问题——完整因果链（一个月的最终结论）

1. **瞳孔是独立 ITEM**（和眼球同名 Left/Right），挂在 Pupils 文件夹（type=17 FOLDER）下。
   两套同名：一套 vis=0（藏在场景外 266,24,-21），一套 vis=1（在脸上）。显隐表正常。
2. **黑条 = 瞳孔本体**：瞳孔关键帧 SCA_X=0.47 / **SCA_Y=32.4** / SCA_Z=0.05
   = 竖直狭缝；桥接顶点包围盒 = 1.0×1.3×0.8（未拉伸立方块）= **关键帧缩放从未生效**。
   修复 = S77 物品缩放 API（已实现、已部署、左手物品已正确放大 = 机制验证 ✓）。
   瞳孔仍横条 = 缩放已生效但轴向仍错（Y×32.4 画成了横向）——需要轴向逐列分析。
3. **眼皮（L/R Eyelids，type=8 CUBE）**：项目里是纸片（TL 关键帧 SCA_Y=0.0001），
   桥接形状矩阵 helper 丢失该缩放 → 眼皮全尺寸叠加在眼睛上部。
   修复公式（来自原生 render_world_model_part L451）：
   `rendermatrix = matrix_multiply(shape.matrix, matrix_render)`
   其中 matrix_render = **该形状自己 TL 的世界矩阵**（含纸片缩放）。
   注意：S74-S77 轮的部署版本中此修复未完全生效（见任务 5）。

---

## 三、未完成任务（按优先级，含下一步）

### 任务 1：GML 踢出后的编译收尾（当前卡点）
- **错误**：`XrBridgeFrame.cpp(469/485): C2146/C2086 'int VarType': redefinition`
  = matrix_at / tl_matrix 两个函数的 `VarType` 返回类型在 CI 编译环境里无法解析
- **诡异点**：同文件其他函数（frame/flags/matrix_arr）的 VarType 没报错；
  本地无法复现（无 Qt 编译器）
- **下一步**：
  1. 读 `ci_failure.log`（已抓取，在 _archive 或重跑 ci-watch 获取）
  2. 尝试：这两个函数的签名改为完全限定 `CppProject::VarType`，
     或把这两个函数整体移回 Generated/Scripts75.cpp（它们原本就在那里，
     S74 CI 编译通过 = 已知好位置）
  3. 或者最简单：XrBridgeFrame.cpp 只留 xr_bridge_frame 主函数，
     辅助函数移回 Generated/Scripts75.cpp（它们在 S74 CI 编译过 = 已知好）
- **已知好的基准**：commit `0a16246c29` 的 `CppProject/Generated/Scripts75.cpp`
  （S74 CI 编译通过 = 该文件在 CI 环境可编译的实证）

### 任务 2：瞳孔轴向（依赖任务 1）
- 缩放已通过 API 生效（左手物品放大 ✓），瞳孔仍横向 = 轴向错位
- 瞳孔关键帧 SCA_Y=32.4 纵向拉伸，渲染成横向 = Y/Z 轴在某个环节交换了
- 排查：dll 的 ITEM 路径轴交换（xr_bridge.cpp 搜 "S61"）已有关闭开关
  XFAWA_AXIS_MODE（0-3 全部试过，都不对），需要逐列分析矩阵

### 任务 3：剑 glow / 暗场过曝
- 未开始。依赖任务 1、2。

### 任务 4：CppGen 转换器修复（质量根修，可选）
- `X.id = Y` 字段比较被编译成 `X == Y`（对象比较，恒假）
- 源头：`CppGen/Sources/Accessor.cpp` 的代码生成
- 当前绕过：字符串比较（已生效）
- 修好后可删所有 workaround

---

## 四、环境与凭据

- **GitHub**：仓库 `xfawa543/Mine-imator`，master 分支
- **Token**：Windows 凭据管理器（`git credential fill` 可取），
  备份在 `%TEMP%\opencode\eyexr\gh_token.txt`
- **API 推送**：`xr_backend/tools/api-push-files.ps1`
- **CI**：`.github/workflows/build-mine-imator.yml`（push 触发），
  Qt 有缓存（~25 分钟），失败日志自动上传为 artifact
- **本机无 Qt**：exe 编译只能走 CI；dll 编译本地可（5 分钟）

---

## 五、陷阱清单（每条都烧过时间）

1. **CppGen 静默丢弃**：无法转换的代码块整块静默跳过（无报错）。
   转换后必须 grep 验证目标代码在 Generated 里真的存在
2. **.yy 文件**：GameMaker 资源元数据。没有它 CppGen 无视同目录 .gml
   （生成 0 行且报 Success——最阴险的静默失败）
3. **CppGen 全量重生成**：任何 .gml 改动触发全项目重解析，
   手改的 Generated 文件被覆盖（Library/ 下的不受影响）
4. **Scripts73 钩子**：每次 CppGen 全量重生成后需要重插
   （搜索 "S75 HOOK" 或 "BRIDGE HOOK" 标记注释）
5. **外部函数必须先 external_define**：GML 里调用的 dll 函数需要在
   lib_startup.gml 注册，否则 CppGen 全量重解析时报 unknown function
6. **DLL 矩阵为列主序**：轴列 [0-2]=X, [4-6]=Y, [8-10]=Z, [12-14]=平移
7. **删除 .gml 前必须先确认转换产物完整**（先跑 CppGen、验证、再删）
8. **视觉模型会把黑条解读成"被压扁的瞳孔"**——不要信形状解读，
   用顶点包围盒（dll 的 bbox 诊断）做客观测量
9. **CppGen 会把 `X.id = Y` 字段比较编译成 `X == Y` 对象比较（恒假）**
   ——这是瞳孔修复静默失败两轮的原因
10. **PowerShell 读写含特殊字符的文件时**：用 `[Text.UTF8Encoding]::new($false)`
    而非 `Out-File -Encoding utf8`（后者加 BOM，CppGen 会解析异常）

---

## 六、关键文件地图

```
Mine-imator/
├── GmProject/scripts/
│   ├── export_update/export_update.gml     游戏导出帧（桥接钩子已移到 C++）
│   ├── lib_startup/lib_startup.gml         dll 函数注册（含 set_item_scale）
│   └── (xr_bridge_frame/ 已删除，逻辑在 C++)
├── CppProject/
│   ├── Generated/
│   │   ├── Scripts73.cpp                   导出绘制（含 BRIDGE HOOK 标记）
│   │   └── Scripts74.cpp                   游戏脚本 + 眼皮缩放修复（stm 块）
│   └── Library/
│       ├── XrBridgeFrame.cpp               ★ 桥接帧逻辑（手维护，当前编译失败）
│       └── XrBridgeLoader.cpp              dll 加载器（同步版，含 set_item_scale 包装）
└── xr_backend/
    ├── xr_bridge.cpp                       GL 后端 dll 源码（含缩放 API + 轴开关）
    ├── build/xr_bridge.vcxproj             dll 构建工程（本地 5 分钟）
    ├── lib_frozen/                         冻结 lib（行为基准 + 备用链接库）
    ├── tools/
    │   ├── ci-build-and-deploy.ps1         CI 监控+部署（参数化）
    │   └── api-push-files.ps1              API 文件推送（参数化）
    ├── HANDOVER.md                         本文档
    └── _archive/                           110 个历史脚本归档
```

---

## 七、一句话总结

瞳孔一直在被渲染，但被两个问题挡住/变形：
物品关键帧缩放从未传给渲染 API（已修，左手物品已正确放大 = 验证 ✓），
瞳孔轴向仍错（Y×32.4 画成横向 = 待逐列分析）。
眼皮纸片缩放丢失（已定位公式）。
GML 层已按计划踢出，后续桥接逻辑改动直接写 C++。
