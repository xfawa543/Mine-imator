# Mine-imator XR 桥接规范（BRIDGE_SPEC）

> 目的：把逆向出来的 MI 渲染语义、架构约束、踩坑教训全部固化成文档。
> 新会话先读这个文件，不要重新考古。
> 最后更新：2026-11-21

---

## 1. 架构总览

```
Mine-imator.exe (CI 构建, GameMaker, D3D11 编辑器渲染不动)
  └─ XrBridgeLoader.cpp (注入层, CppProject/Library/)
       ├─ LoadLibrary("xr_bridge.dll") + GetProcAddress 校验 (21 个导出)
       ├─ 自动导出: XR_AUTO_PROJECT/FPS/END 触发, 无需人工点 UI
       └─ 每帧转发 MI 的 CPU 顶点缓冲(指针, 不过磁盘)
            └─ xr_bridge.dll (s2b_bridge, 本地构建, 永不随 CI 发布)
                 ├─ GML 侧钩子: xr_bridge_frame.gml 按 tl 类型喂场景数据
                 ├─ 编码器: 帧直接进 in-process libx264
                 └─ tile_exp/xgraphics.lib (GL 4.4 CORE 渲染)
                      ├─ 离屏 FBO 渲染 + 读回 (强制, 见 §3.1)
                      ├─ S36 灯光+后期: 曝光→tonemap→gamma
                      └─ 读回 → dll → SaveBmp(可选) / 编码器 mp4
```

- exe = CI 产物（`xfawa543/Mine-imator`, workflow `build-mine-imator.yml`）
- dll = 本地构建，部署到 `mineimator\releases\Mine-imator_S4_fa1feea_s4b\`
- lib = `tile_exp\build_hybrid\Release\internal\xraphics.lib`（**构建 dll 前必须先重建 lib**）

---

## 2. MI 渲染语义（逆向成果，勿再推导）

### 2.1 坐标系
- MI 顶点/矩阵/灯光为 **y/z 交换约定**（S37 修复）。所有上传前统一交换。

### 2.2 顶点结构（36 字节，`CppProject\Render\Vertex.hpp`）
| 偏移 | 字段 |
|---|---|
| 0-12 | pos (3×f32) |
| 12-16 | normal (3×u8? 按 UNPACK_VERTEX_WAVE 解包) |
| 16-20 | color (0xAARRGGBB, 字节序 B,G,R,A) |
| 20-28 | uv (2×f32) |
| **28-32** | **data: bits 8-15 = 顶点烘焙 emissive (vCustom.z)** |
| 32-36 | tangent |

- 着色器只读 color 低 3 字节做颜色；alpha 字节 = 信息性（真实 alpha 走 per-draw uniform 侧通道，S4v）。

### 2.3 自发光（S38，原生公式）
```
emissive = max(uEmissive, vCustom.z * uDefaultEmissive)
dif += emissive;  col.rgb *= dif;
```
- `uEmissive` = **tl 级 uniform** = `value_inherit[e_value.EMISSIVE]`
  （`render_world_tl.gml` L119-123，对全部 tl 类型含 TEXT 生效）
- `vCustom.z` = 顶点烘焙（§2.2 data bits 8-15）。**f475 实测该模板全部 = 0**
  → **tl 级 uniform 是主要自发光源**，剑/拳头/节奏灯都靠它。
- uDefaultEmissive = 常量 uniform。
- **重接方案（勿用旧法）**：旧法 = 顶点 UV 侧通道塞第 3 float（已证与回归无
  关但已回退）。新方案 = **per-draw 侧通道**（仿 S4v alpha 的 uniform 路线），
  不碰顶点属性。

### 2.4 染色链（S29/S30/S35）
- `value_inherit[e_value.RGB_MUL / ALPHA / MIX]` 三元组；TEXT tl 同样受链影响。
- 剑紫色问题 f1680 实测：tint=白 / mix=关 / 纹理内容正常 → **染色链排除，
  嫌疑 = emissive**。

### 2.5 灯光（S36，已端到端实测）
- 光 0 = 太阳（无衰减），1+ = 点光。
- 公式：`col × (vDiffuse + uAmbient) × exposure → tonemap → pow(1/gamma)`
- 实测数据（Feel 模板）：`lights n=2 sun=(-0.000,0.707,0.707)
  amb=9203814(≈0.15,0.42,0.55) tm=0 exp=1.0 gamma=2.2
  data0=(pos=-0,883.88,883.88,625 | col=2.00,1.94,1.79)`

### 2.6 文字
- 机制：桥接 GML 侧自调 `render_update_text / render_update_item`（S33）。
- **已知问题：文字呈黑色实心**——几何/覆盖率正确，坏的只是填色来源
  （染色链 RGB_MUL 或文字纹理内容）。范围已收窄到"颜色这一条线"。

---

## 3. 硬约束与踩坑记录（每条都是真实事故）

### 3.1 窗口表面 < 导出尺寸 → 必须离屏 FBO（拳头拉长事故）
- MI 窗口 drawable 只有 **1370×749**（S4p 时代就写在 bat 注释里！）。
- 不走离屏 FBO 时网格渲染进窗口表面，4K 读回越界 → 几何错乱（"拳头拉长"）。
- **修复已固化**：dll init 里 `_putenv("XFAWA_FBO_TEST=1")` 强制，bat 忘设也安全。
- `XFAWA_XAA_GPUMERGE`（9-tap GPU merge）= 可选开关，AA=none 时根本不跑，勿混淆。

### 3.2 CRT 环境快照 vs Win32 环境变量（第二次部署事故）
- lib 用 `getenv` 读变量 = 读 **CRT 启动时的快照**；
- dll 里 `SetEnvironmentVariableA`（Win32 层）**对 getenv 不可见**；
- **必须用 `_putenv`**（改 CRT 副本）。两个都调最稳。

### 3.3 部署验证方法论
- CI 工件内 exe 的 LastWriteTime = **CI 构建机时钟**，不代表陈旧；验证用**文件大小**。
- 二进制 ASCII 串检查只对 GetProcAddress 的**字面量**有效（"S30 后没部署 exe" = 已证伪的虚惊）。
- 导出名清单以 loader 的 GetProcAddress 列表为准（如 `xr_bridge_frame` 从不存在，实际是 begin/read/end_frame 三件套）。

### 3.4 构建纪律
- **顺序：先 lib（xgraphics）后 dll**，dll 链接 `Release/internal/xraphics.lib`。
- MI 进程存活时 dll 被锁 → 链接失败 → Copy-Item 复制陈旧 dll。**部署前先确认 MI 已退出。**
- 构建输出不要只 grep 小写 "error"（MSVC 是 "Error"，大小写敏感会漏报）。

### 3.5 bat 纪律
- **新探针 bat 一律整文件重写**，禁止 replace 链（`run_s35t_text.bat` 经 replace 链实际指向 bridge_s35v 的考古事故）。
- 现役 bat：`run_feel_export.bat`（用户日常导出，未改动）；
  `run_s38h_bmps.bat`（带 VP_LOG 的验证探针，XFAWA_VP_LOG 已配）。

### 3.6 磁盘纪律
- 4K BMP ≈ 33MB/帧。**必须设** `XR_BRIDGE_BMPS_FROM/TO` 只存需要的帧窗口
  （~600MB/轮），否则一轮探针 8GB+，C 盘爆炸（已发生过，32GB 可用为红线）。
- 清理时保留各 bridge 目录的 *.txt（灯光/转储证据）。

### 3.7 运行时序
- MI 载入 2-4 分钟（`Data\log.txt` 出现 "XR bridge init ok" 才算开始导出）。
- 探针等待 ≥420s；`(NO PIXELS)` 标记 = 良性（仅指未存 BMP，帧照常进编码器）。
- **Stop-Process 会同时杀掉用户正在跑的导出**——探针前确认用户没在导出。

### 3.8 CI / git
- workflow dispatch URL: `https://api.github.com/repos/xfawa543/Mine-imator/actions/workflows/build-mine-imator.yml/dispatches`
- Authorization 头必须 `token $t`（`Bearer $t` 报 format invalid）。
- token 获取：`git credential fill`（需要 stdin 喂 protocol/host，见会话记录）。
- git push 需重试（网络 "Recv failure: Connection was reset"，重试可过）。
- Qt 缓存偶发逐出 → CI 重试可过。

---

## 4. dll 导出面（API 清单，以 loader 为准）

init / begin_frame / read_frame / end_frame / draw_mesh / set_matrix /
set_shape_matrix / tex / set_texture / set_uvrect / register_item_tex(2) /
set_tex_for / set_bg / set_bg_image / set_draw_alpha / set_draw_color /
set_draw_mix / set_draw_emissive / set_lights

- `xr_bridge_set_draw_emissive(double)`（S38 新增，GML 侧 per-tl 调
  `value_inherit[e_value.EMISSIVE]`；lib 侧 `XrTileSetDefaultEmissive` 已就位，
  顶点推送已回退待重接）。
- commit `ae9cc54` = GML/loader 接线，CI run 44719324959 构建成功（产物未过期）。

---

## 5. 诊断工具清单

| 工具 | 开关 | 用途 |
|---|---|---|
| S19 VBO 回读 | XFAWA_DIAG 类 env | 验证 CPU 顶点 == GPU 输入 |
| S21 离屏 FBO | `XFAWA_FBO_TEST=1`（已 dll 强制） | 精确尺寸渲染+读回 |
| S22 属性位置 | VP_LOG 自动 | attrLoc aPos=0 aNormal=1 aColor=2 aUV=3 |
| S34 逐 draw 转储 | `XFAWA_MESH_DUMP_FRAME=<n>` | 单帧全部 draw：纹理/注册表/alpha/tint/mix/emissive |
| BMP 帧窗口 | `XR_BRIDGE_BMPS=1` + `FROM/TO` | 指定帧范围出图（必配 FROM/TO） |
| vp_log | `XFAWA_VP_LOG=<路径>` | fbotest/diagfbo/diaguni 等运行时诊断 |
| 纹理转储 | 自动，cap 48 | 每纹理一张（4K page 转储 1 张） |

---

## 6. 当前状态与已知缺口（按优先级）

1. **emissive 重接**（主线）：per-draw 侧通道方案（§2.3），修剑紫色 + 10-13s
   节奏灯 + 拳头发光。当前 dll = bisect 态（顶点推送关闭，拳头不发光）。
2. **贴图糊**：图集小格 4K 放大导致；先做同帧同物件原生/桥接并排对比定位。
3. **眼睛/瞳孔**：三个覆盖层 tls（"Human Ver No Eyes.png"+"Pupil Texture.png"+
   "Eyelids"）自身取值链（相对变换/继承/alpha）；需先做 GML 转储定位。
4. **文字黑色实心**：填色来源（RGB_MUL 链或文字纹理内容），范围已收窄。
5. 雾 / 3D 天空 / 高画质路径：未做。

---

## 7. 调试方法论（血泪总结）

- **对照物第一**：任何画面差异，先拉原生同帧（用户的
  `Feel Invincible Meme25.mp4` = 原生参考；Meme73 = S38 前桥接参考）并排比。
- **二分要验证部署**：每轮 bisect 前确认 dll 真的被替换（时间戳+大小+行为）。
- **一变量一轮**：探针只改一个变量，别合并假设。
- **先排数据后查管线**：S34 转储看 draw 数据 → 正确则查 GL 上传/绘制，错误则查
  dll 读数。f228 事故花了 6 小时才走这条路，教训是别让"理论检查"代替"数据验证"。
- **用户环境 = 真实环境**：探针 bat 尽量复刻用户 bat 的 env（本次
  XFAWA_FBO_TEST 差异 = 教训本体，现已 dll 强制消除该分歧）。

---

## 8. 关键路径速查

```
dll 源      test_results\real_anim_bridge_20261024_151839\s2b_bridge\xr_bridge.cpp
lib 源      test_results\real_anim_bridge_20261024_151839\tile_exp\OpenGLBackend_tile.cpp
GML 钩子    mi_integration\Mine-imator\GmProject\scripts\xr_bridge_frame\xr_bridge_frame.gml
GML 启动    mi_integration\Mine-imator\GmProject\scripts\lib_startup\lib_startup.gml
loader      mi_integration\Mine-imator\CppProject\Library\XrBridgeLoader.cpp
原生参照    mi_integration\Mine-imator\GmProject\scripts\render_world_tl / render_world_text
顶点定义    mi_integration\Mine-imator\CppProject\Render\Vertex.hpp
原生着色器  mi_integration\Mine-imator\GmProject\shaders\shader_color_fog_lights\
部署目录    mineimator\releases\Mine-imator_S4_fa1feea_s4b\
探针目录    mineimator\runs\feel_runs\bridge_s38*\
ffmpeg      mineimator\tools\ffmpeg.exe
用户导出    mineimator\Feel Invincible MemeNN.mp4（25=原生参考, 73=S38前桥接参考）
```
