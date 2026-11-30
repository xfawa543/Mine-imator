# 交接文档 — Mine-imator XR 桥接 · S78（根因全修 + GML 冻结）

日期：2026-11-30
状态：**全部根因已定位并修复（代码层）**；exe 侧待 CI 编译验证，dll 侧已本地编译通过。

---

## 一、本轮修复了什么（S78）

### 根因 1：`matrix_build` 组合顺序错误（游戏级，本次最大发现）
- 位置：`CppProject/Gml/RenderFunc.cpp` `matrix_build()`
- 旧代码 `(S*R)^T*T` 数学上 = **T·S·Rᵀ**：缩放被施加在**旋转之后的轴**上。
  GameMaker 语义是 **T·R·S**（缩放先作用于原始网格轴）。
- 受害者 = 所有"各向异性缩放 + 旋转"的 tl：
  - 瞳孔（SCA 0.47/32.4/0.05）→ 竖直狭缝画成横向黑条
  - 眼皮（SCA_Y=0.0001 纸片）→ 压扁方向错误 = 全尺寸黑条盖眼
- 未受影响 = 均匀缩放或无旋转 → 所以整个游戏其他部分一直正常，
  左手物品缩放"验证通过"（均匀缩放对两种顺序等价）。
- 修法：`Scale * Rotation().GetTransposed() * Translation`（= T·Rᵀ·S）。
  无缩放/无旋转情形与旧代码**逐位相同** → 严格只修坏的 case，回归风险极小。
- S72 的 shape-TL 修复（`xr_bridge_shape_tl_matrix`）一直空转：
  它用 `t.id == sid` 匹配，但 tl 实例 id 与 obj_model_shape 实例 id
  属于不同 id 空间，**永不相等**（这也解释了"眼皮修复未完全生效"）。
  GML 忠实保留该路径（无害），真正的眼皮修复来自 matrix_build。

### 根因 2：S77 set_item_scale 旁路（三重缺陷，已整体拔除）
- dll 在 CPU 烘焙**之后**按列缩放（= 最终世界系、旋转链之后、
  MI 轴序乘 Y-up 列、跨 draw 泄漏给同帧后续所有绘制）。
- 原生根本没有这个旁路——物品缩放本该经 matrix_render 流动。
- 处置：dll 删除 s_itemScale/导出函数/重置/按列缩放；exe 侧调用点删除。
- **部署注意：新 exe 必须配新 dll**（matrix_build 在 exe 里）。

### 根因 3：桥接帧 WIP 是坏的（CI C2065/C2146 级联的真相）
- 旧 XrBridgeFrame.cpp（CppGen 提取 + 手补）有 6 处结构损伤：
  静态变量声明在 `if(!is_cpp())` 早退分支内（正常路径全部 undeclared）、
  相机块被砍头（cm 未声明）、可见性剔除全丢、每-tl 绘制状态丢失、
  shape-TL 修复语义漂移（`rm = sm*stm`，GML 原文是 `rm = stm` 替换）、
  助手函数定义丢失（CI C2146@469/485 的来源）。
- 处置：以 git HEAD 里的 GML 原文（858 行，`git show
  HEAD:GmProject/scripts/xr_bridge_frame/xr_bridge_frame.gml`）为规格
  **完整重写**：相机块、剔除、每-tl 绘制状态、register_textures 全量、
  三个 shape 助手、prof 计时，全部归位。函数签名修正为
  `xr_bridge_frame(ScopeAny self)`（匹配 Scripts.hpp 声明）。

### 根因 4：桥接钩子静默丢失
- export_update.gml 的 `xr_bridge_frame()` 被移除（S75 意图移到 C++），
  但 C++ 侧从未插入 → 桥接根本不会运行。
- 修复：钩子插在 `Generated/Gml_Scripts_30.cpp` export_update 内
  （`xr_geo_dump()` 之后、takeover 赋值之前）。

### 补齐：`lib_xr_bridge_reg_png`（瞳孔纹理的正主）
- 物品图集 PNG 直接注册（S56w）：GM 纹理页镜像在集成里是空白，
  所有捕获路线都产白图 = 白瞳孔。loader 侧 Qt 读 PNG → 上传 →
  `register_item_tex2`（逆向格子矩形 -col,-row,gwid,ghei）。
- Scripts.hpp 增加声明；帧循环里 register_textures 每帧调用。

## 二、GML 冻结（踢下台）

- **Generated/ 已提交入库**（.gitignore 移除该行；仅忽略 CppGen.cache）。
- **CMakeLists**：CppGen 脚本转换与构建期重转换包在
  `-DCPPGEN_REGEN=ON`（默认 OFF）之后；资产清单
  （`--assets-manifest`，只写 Assets.cmake 不碰脚本）保留每次配置运行。
- **CI 零改动**：Setup.ps1 的 Ensure-GeneratedSources 见库内 Generated/
  直接跳过；CMake 默认不跑转换 → **GML 对构建完全惰性**。
- 之前 CI 每次构建必跑 `CppGen --clean`（新构建树无 stamp）→
  手改每轮被抹——钩子反复消失的机制，已随之消失。
- GmProject **整体保留**（2801 条资产引用 + datafiles + shaders 仍被
  构建消费；也是重转换的源料与行为对照）。要重转换：
  `cmake -DCPPGEN_REGEN=ON ...`（会抹掉 Generated/ 里的手改——见下）。
- **CPPGEN_REGEN=ON 会抹掉的手改清单**（重插）：
  1. Gml_Scripts_30.cpp 的 BRIDGE HOOK 调用
  2. Scripts.hpp 的 lib_xr_bridge_reg_png 声明
  3. Assets.cmake 会被重新生成（正常）

## 三、验证状态与下一步

| 项 | 状态 |
|---|---|
| dll（xr_bridge.dll） | ✅ 本地 MSBuild 编译通过（S78 清理后零报错） |
| exe | ⏳ 待 CI（本机无 Qt）；推送 master 即触发 |
| 视觉验证 | ⏳ CI 产物 + s57 目录部署 exe+dll 对 → 导出看瞳孔（应竖直狭缝）、眼皮（应纸片贴合）、其余无回归 |
| 剑 glow / 暗场过曝 | ❌ 未开始（原任务 3，无根因分析；本轮未动） |

- 部署配对纪律：**exe 与 dll 必须同轮部署**。
- 若瞳孔仍有问题：帧 600 `_tlcensus.txt` 会打印
  matrix_render 缩放列 + localSCA（逐列对比即可定位）；帧 575-595
  `_pupilvis.txt` 逐帧可见性；帧 598-602 `_itemdiag.txt` 物品状态。
- 网络注意：2026-11-30 GitHub 连接间歇性 reset（fetch/push 失败），
  推送失败时重试或走 `xr_backend/tools/api-push-files.ps1`。

## 四、关键文件地图（S78 后）

```
Mine-imator/
├── CppProject/
│   ├── Generated/                  ★ 已入库 = 构建唯一事实源
│   │   ├── Scripts30.cpp           export_update（含 BRIDGE HOOK）
│   │   ├── Scripts.hpp             含 lib_xr_bridge_reg_png 声明
│   │   └── Assets.cmake            资产清单（配置期刷新）
│   ├── Gml/RenderFunc.cpp          matrix_build T*R*S 修复 ★
│   ├── Library/
│   │   ├── XrBridgeFrame.cpp       桥接帧（以 GML 原文为规格重写）★
│   │   └── XrBridgeLoader.cpp      + lib_xr_bridge_reg_png
│   └── CMakeLists.txt              CPPGEN_REGEN 开关 ★
├── GmProject/                      保留：资产 + 重转换源料（已惰性）
├── xr_backend/
│   ├── xr_bridge.cpp               S77 旁路已拔除 ★（本轮首次入库）
│   ├── build/xr_bridge.vcxproj     dll 本地 5 分钟（已验证 ✅）
│   └── HANDOVER.md                 本文档
└── .github/workflows/build-mine-imator.yml   零改动（冻结自动生效）
```

## 五、一句话总结

瞳孔/眼皮两个月的病根是 `matrix_build` 把缩放放到了旋转之后
（T·S·R），S77 旁路是给这个病打的错位补丁，CI 红是桥接帧 WIP 的
结构性损伤，钩子丢失让一切静默。四者本轮全部修复；GML 通过
"Generated 入库 + CppGen 默认关闭"彻底退出构建管线。
剩余：CI 编译验证 → exe+dll 成对部署 → 视觉确认 → 剑 glow。
