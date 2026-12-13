# mc2-pi-zh：中文补丁作战地图

本仓库 fork 自 [nicholasthorn/mc2-pi](https://github.com/nicholasthorn/mc2-pi)（默认分支 `pi-port`），
上游是 [alariq/mc2](https://github.com/alariq/mc2) 的加固 fork（网络多人 / mod 支持 / 崩溃与 UB 修复 / CI 测试）。

本分支的唯一目标：**在不碰引擎主体的前提下，加入简体中文支持。**

---

## 1. 许可边界（重要，别踩）

| 内容 | 许可 | 依据 |
|---|---|---|
| 微软共享源码（`code/`、`GUI/`、`MCLib/` 原始文件） | 微软 Shared Source Limited Permissive License | `EULA.txt`，尤其 3.E：源码形式分发只能用这份许可 |
| 移植/加固引擎代码（上游作者 + 本 fork 的修改） | GPL-3.0 | `license.txt` |
| 美术资产 / 游戏数据 | **不在本仓库**，非商业分发 | EULA 3.A；上游 `.gitignore` 明确忽略 `data`、`*.fst` |

**规则**：新增的中文补丁代码可以标 GPL3；修改微软原始源码文件时保留原文件头版权声明，
不要整体改成"本仓库 GPL3"。分发时两个许可文件都要在。

---

## 2. 数据资产（仓库外，避免 LFS 与许可问题）

上游设计：游戏数据不从源码仓库分发。本分支沿用：

- 数据目录（目录联接，零复制）：`G:/Projects/mc2-pi-zh-data/`
  → 指向 `G:/Projects/MechCommanderIIFix/work/mc2port_test/mc2-win64-v0.1.3`
- 内容：发行包自带完整数据（`.fst` 纹理 175MB、电影 178MB、音效 148MB、`.glyph` 字体等）
- `.gitignore` 已忽略 `data` / `*.fst` / `*.zip` 等，**不要 `git add` 任何游戏资产**
- 仓库已有 LFS：`*.zip` → LFS（上游的 `3rdparty.zip`），无需新增 LFS 规则

> 175MB 的 `textures.fst` 超过 GitHub 单文件 100MB 硬限制。若将来真要入库资产，
> 必须走 LFS 且在推送前确认 —— 目前的设计是不入库，从根源避开。

---

## 3. 中文补丁的两个关键入口（源码已确认）

### 3.1 文本：`GameOS/gameos/gameos_res.cpp`

字符串查询最终走 `gos_GetResourceString(handle, id)`，内部已有一套**外部字符串覆盖机制**：

```
gos_GetResourceString(handle, id)
  ├─ id >= kRuntimeStringBase  → addRuntimeString() 注册的文本
  ├─ pstrres->getStringByIdFptr(id)  → mc2res.dll 内置表
  └─ getExtraString(id)  → 外部 mc2res.dll / mc2xres.dll 的 PE 字符串表
       └─ chooseResourceString(str, extra, replacesTable) 决定用哪个
```

**含义**：汉化未必需要重编译 DLL。可行路线优先级：

1. **最轻**：构造一张 `id → 简体中文` 的 PE 字符串表（照 `mc2res.dll` 格式），
   替换数据目录里的 `mc2res_64.dll`，让 `getExtraString` 读到中文。
   —— 但注意：`chooseResourceString` 里"游戏表里有真文本时，真文本优先"，
   所以要让中文覆盖，得走 `mc2xres.dll`（`replacesTable=true`，整表覆盖）那条路。
2. **次轻**：加 `kRuntimeStringBase` 以上的运行时字符串注册。
3. **最重**：改 `mc2res.cpp` 重编译资源 DLL。

字符串 ID 来源：微软共享源码里的 `Script1.rc` + `resource.h`（4404 条 `#define IDS_xxx`）。

### 3.2 字形：`GameOS/gameos/gos_font.cpp`

当前字体是单字节 `.glyph` 图集：

```cpp
int32_t pos = c - gi_.start_glyph_;   // c 是单个 char
```

GBK 双字节会被拆成两个字符查表 → 显示不出来。另有一个**只有声明没有实现**的 DBCS 类：
`GameOS/include/font3d_dbcs_storage.hpp` 的 `gos_DBCS`（微软原版头文件，quad/纹理/字形格子齐全）。

可选路线：

- **接 TTF**（推荐先评估）：改取字函数，单字节索引 → UTF-8/GBK 解码 + SDL_ttf 光栅化，
  与现有 OpenGL 纹理管线对接。上游已依赖 SDL2_ttf。
- **补 DBCS 类**：照头文件实现 `gos_DBCS::Render()` 等，工作量大但结构清晰。

现有可利用线索：`code/mechicon.cpp:936 IsDbcsString()` 已在用 `IsDBCSLeadByte` 判断双字节，
说明引擎对 DBCS 并非完全陌生。

### 3.3 实证更新（2026-12-01，本地抽表后确认）

**繁中文本源已定位**：`I:/LocalGames/Mech_Commander_2/mc2res.dll` 的 RT_STRING 表里
有 **3993 条字符串，其中 3763 条含繁体中文**（UTF-16），ID 从 10000 起，内容完好。
（`mc2resUS.dll` 是 1779 条纯英文，0 中文。）抽取工具 `tools_zh/extract_zh_strings.py`，
简体版 `tools_zh/make_simplified.py`（opencc t2s），产出 `zh_traditional.json` / `zh_simplified.json`。

**中文在链路上被吞的确切位置**：`GameOS/gameos/utils/pe_strings.cpp` 的 `toCp1252()`——
注释明写 "anything else becomes '?'"，所有 UTF-16 汉字输出成 `?`。这是第一处阻塞点。

**完整链路三处阻塞点**：

| # | 环节 | 结论 |
|---|---|---|
| 1 | `pe_strings.cpp` UTF-16→cp1252 | 中文变 `?`，必须改成 UTF-8 输出 |
| 2 | `cLoadString` (`mclib/utilities.h`) 用 `strlen`+`memcpy` 到 `char*` | UTF-8 以 `\0` 结尾，**天然兼容，不用改** |
| 3 | `drawText` (`gameos_graphics.cpp`) `const char c = text[i+pos]` 单字节取字 | 必须改成 UTF-8 解码；且 glyph 图集无汉字 |

**为什么"塞汉字进 .glyph 图集"不划算**（实测格式）：
`assets/graphics/*.glyph` 每份 7156 字节 = 20 字节头 + 223×32 字节字形条目，
`start_glyph=32`，覆盖 ASCII 32..254 连续区间，配 `.bmp` 图集。
`getGlyphMetrics` 用 `pos = c - start_glyph_` 连续索引——要支持汉字必须填满 32..0x9FFF
约 4 万个条目的空洞，图集纹理会大到不可行。**结论：接 SDL_ttf 动态光栅化是正解**
（上游已依赖 SDL2_ttf），需同步改 `drawText`/`findTextBreak`/`calcTextHeight` 的按字节算宽逻辑。

---

## 4. 工作流约定

- 中文补丁作为**独立分支的小提交集**，不直接改 `pi-port`；
  这样 `git fetch upstream && git merge upstream/pi-port` 时冲突最小。
- 每个改动写清"改了哪个函数、为什么"，便于回退。
- 上游 README 明确欢迎 AI 辅助，但要求"理解代码，不是乱扔提示词"——本分支遵守。

## 5. 同步上游

```bash
git fetch upstream
git merge upstream/pi-port
```

---

## 6. 已实现：明文覆盖层（2026-12-01）

按"不碰二进制 DLL、明文读取"的思路，改动已落地在 `GameOS/gameos/gameos_res.cpp`：

- 环境变量 `MC2_ZH=cn|tw`（或 `MC2_ZH_FILE=<路径>`）启用，默认关闭 = 英文行为不变
- 读明文 UTF-8 `id<TAB>text`（`zh_cn.txt` / `zh_tw.txt`，各 3763 条）
- 在 `gos_GetResourceString` 的 `chooseResourceString` 之后查表，命中即返回 UTF-8
- **不碰 `pe_strings.cpp`**：DLL 表继续走 cp1252，中文根本不进那条损耗路径
- 验证：独立编译 C++ 加载逻辑，成功读入 3763 条、UTF-8 中文完好（沙漠矮木丛），exit=0

字典流水线：`extract_zh_strings.py`（抽繁中）→ `make_simplified.py`（OpenCC t2s）→ `export_tsv.py`（出 TSV）。

**仍未做（中文显示的前提）**：`drawText` 目前 `text[i+pos]` 单字节取字，
UTF-8 中文会被拆成多个字节查 glyph 表 → 显示方块。必须接 SDL_ttf 动态光栅化，
并同步改 `findTextBreak` / `calcTextHeight` 的宽度计算。字典层是就绪的，渲染层是下一步。

本地分支提交：`fd5dac6`（fork 说明）→ `0242294`（抽表工具/双表）→ `6cf23a3`（运行时覆盖层/TSV）。
**均未推送 upstream**，供先本地测试、再通知上游作者取用。

---

## 7. 已实现：TTF 动态渲染（2026-12-01）

字典层就绪后，渲染层分四步落地，全部在 `gameos_graphics.cpp` / `gos_font.h`：

- **UTF-8 解码**：`drawText` 不再单字节取字，改用 `zhUtf8Next`；`findTextBreak`
  与 `gos_GetTextExtent` 同步。否则一个汉字被拆成三字节，各查各的 glyph。
- **运行时图集**：`zhBuildRuntimeAtlas` 用 SDL2_ttf 光栅化，`TTF_RenderUTF8_Blended`
  之后用 `SDL_GetRGBA` 取 alpha 写灰度 mask（shader 采样 `mask.xxxx`）。
  **不能直接 memcpy surface**：RGBA8888 在小端字节序是 A,B,G,R，拷过去就是实心块。
- **图集是 bottom-up**：`gm.v` 必须按 `copy_y - put_y - box_top_off` 换算，
  按 top-down 写会让字形上下撕裂。
- **统一 CJK 字框**：汉字一律 `fontPx×fontPx` 的 em 框、advance = fontPx、
  笔画在框内居中。用各自 ink bbox 会让「役」偏小、「戏」偏高，整行基线不齐。
- **字号来源**：资源名 `AgencyFB17.d3f` / `ArialNarrow8.d3f` 末尾数字即像素高；
  本地化 DLL 的字体名（新細明體、華康新儷粗黑）没有数字，默认 12px。
- **宽度计算**：`zhUtf8Next` 内部自己推进 pos，调用方的 `step` 必须是 0。
  原先写 1，每字多跳一字节，宽度算成 311（真实 434），居中起点偏右，
  底部版权两行被推出屏幕。
- **超采样**：按图集单元上限自动取倍率，`fontPx*ss` 光栅化 + `TTF_HINTING_NONE`
  （hinting 会把笔画吸附回整像素，抵消增益），采样改双线性；`MC2_ZH_SS`
  可强制覆盖。800×600 逻辑帧放大到 2560 宽时，文字不再发糊。

## 8. 已实现：启动弹窗走宽字符（2026-12-01）

引擎本地化字符串是 UTF-8，而 ANSI 版 `MessageBox` 交给系统代码页（简中 GBK），
一屏中文全变生僻字。改法：

- `mc2TextToWide`：先按 `CP_UTF8 | MB_ERR_INVALID_CHARS` 试，失败回退 **cp950**
  （台版 DLL 里的 Big5 原始文本），都失败才退回 ANSI 路径。
- 启动阶段 5 处弹窗（交换文件、硬盘空间、Voodoo3、检测提示、检测完成）
  统一走 `mc2MessageBox`。
- 60024 / 60026 文案重写：原译文让玩家去「【程式集】→ Microsoft Games →
  设定硬体组态」，这在移植版里根本不存在。

配套留了 `tools_zh/probe_msgbox.py`：用 EnumWindows 读弹窗的标题/正文/按钮，
不用进游戏就能验证对话框文案，也不依赖截图。

## 9. 已实现：百科卡死 + 简报文字溢出（2026-12-02）

繁体版点击主菜单「战争大百科」必卡死，任务简报长中文溢出框体。两者共用
一个根因，日志（run_tw.log）帮不上忙——死循环不写日志，一份正常通关日志
里没有任何线索。

**根因**（本地插桩抓到铁证）：`gui/afont.cpp` 的 `aFont::height()` 用一套
单字节/DBCS 手工折行（`isleadbyte` / `_mbsinc` / `pTmp = pLastWord`）。UTF-8
中文下 `_mbsinc` 每字节推进不稳，回退与前进净位移为 0，`pTmp` 在文本第
71~111 字节间来回震荡，**5.67 亿次迭代永不结束**（`lineCount` 涨到 2465 万）。
英文/DBCS 单字节不会触发。同一函数算出的折行行数与 `drawText()` 的 UTF-8
折行（`findTextBreak`）不一致，列表项高度算短 → 长简报文字画出框外。

**修复**：
- 新增 `gos_TextWrappedLineCount(text, regionWidth)`（`gameos.hpp` /
  `gameos_graphics.cpp`），复用引擎已 UTF-8 化的 `calcTextHeight`。
- `aFont::height()` 删掉整套 DBCS 循环，改调该函数——**布局与绘制用同一套
  折行算法**，从根源消除溢出，也杜绝死循环。
- `calcTextHeight` / `drawText` 的折行循环加"前进保证"：`findTextBreak`
  返回 0 时强制推进一个 UTF-8 码点，任何极端文本都不会再原地打转。

**验证**（不靠截图，纯本地烟测 + PrintWindow）：
- `-uismoke` 百科 walk：修复前中文 60s 超时卡死（英文 0.9s 通过）；修复后
  繁中/简中/英文三模式全部通过 8 个屏幕（主菜单 → 6 个百科 tab → 返回），
  EXIT=0。
- 超长简报串 id 55002（1233 字节）离线折行：31 行 / 527px，正确收进框体；
  修复前该串正是触发死循环的输入。
- PrintWindow 抓 `briefing` 屏幕确认文字在框内；简报→机库→整备 UI 流程中文
  模式全程走通。

## 10. V1 发行包的资产构成：电影/语音是台版，其余是移植版（2026-12-02）

发行包 `机甲指挥官2-中文完整版-V1.zip`（604.4 MB / 727 文件 / CRC 通过）。
这不是「整套台版」，而是一个刻意混合的构成：

| 部分 | 来源 | 说明 |
|---|---|---|
| 语音 `data/sound/*.wav`（276 个） | **台版中文配音** | 覆盖移植版原英文语音 |
| 过场 `data/movies/*.mpg`（185 个） | **台版光盘** `J:/DATA/MOVIES/*.BIK` 转码 | 76 个带中文音轨，109 个原盘无配音 |
| 任务 / `fst` / UI / 地图 / 字体（35 个 `.pak`） | **移植版** | 保持英文底层，不动 |
| 中文文本显示 | 本补丁 TTF 动态渲染 + 台版文本表 | `zh_tw.txt` / `zh_cn.txt` 覆盖层 |

**为什么不全用台版**：实测整套台版资产会导致任务失败——ABL / `fst` 路径的
大小写与反斜杠不兼容。所以只搬「台版真正独有且能安全替换」的两样：语音和电影。
任务简报里的中文不是台版 UI 资源，是本补丁用 TTF 实时渲染 + 台版文本表覆盖的结果。

**电影转码**（台版 BIK → 移植播放器能读的 MPEG-1）：

```bash
ffmpeg -i *.BIK -r 24 -c:v mpeg1video -q:v 2 \
  -pix_fmt yuv420p -c:a mp2 -b:a 192k -ar 44100 -ac 1 -f mpeg out.mpg
```

移植版播放器（`pl_mpeg`）硬编码读 `.mpg`，台版安装目录只有 `.bik`，
所以必须转码。76 个带音轨的是 `mp2 / 44100Hz / 单声道`，与台版 BIK 里
`binkaudio` 的中文配音一一对应；另 109 个原盘 BIK 本身无声，转出来也无音轨。

**资产仍不入库**：沿用第 2 节约定，`.gitignore` 忽略 `data` / `*.fst` / `*.zip`，
本仓库只放代码与文本表，发行包在仓库外分发。

## 11. 修复：任务简报前导空格导致部分关卡进不去（2026-12-07）

下游反馈简中/繁中部分关卡进不了文字简报，定位到字表格式：台版 DLL 的
RT_STRING 在长字符串前塞了对齐填充空格（32~105 个），经 `extract_zh_strings.py`
→ JSON → `export_tsv.py` 一路原样带进 `zh_*.txt`。运行期 `zhTable()` 按
`id<TAB>text` 解析，`text = tab + 1`，这些前导空格就落进字符串里。
55000 段（任务简报）47 条全中招，例如 55007 有 99 个前导空格——下游 A/B
验证：去掉后就能正常进入简报。

**修复**（从源头改，避免重生成复发）：
- `tools_zh/export_tsv.py`：导出前 `v.lstrip(' \t')`，每条严格是 `id<TAB>text`；
  同时用 `newline='\n'` 写文件，防止 Windows 文本模式把 LF 变 CRLF
  （`zhTable()` 按 `\n` 切行，残留 `\r` 会带进文本）。
- 从 JSON 源重新导出 `zh_cn.txt` / `zh_tw.txt`，3763 条全部无前导空格、
  LF 换行；繁简内容保持各自独立。
- 交付包 V1 只换字表，exe 未重编（字表是运行时外部文件）；重新打包后
  727 文件、CRC 通过、无 options.cfg。

**验证**：简中 `-uismoke mainmenu,singlemission,briefing,mechbay,pilotready`
全流程 EXIT=0，简报屏幕正常显示；`zhTable()` 加载 3763 条。

## 12. 驾驶员语音改回台版中文（2026-12-10）

玩家反馈驾驶员无线电语音是英文。查 `data/sound/`：276 个散装 `.wav`
早前已换台版，但 34 个 `.pak` 全留了移植版（英文），驾驶员语音实际在
`pilot*.pak` / `sound.pak` / `betty.pak` / `support.pak` 里——所以仍是英文。

**为什么之前不敢换 pak**：台版 pak 是未压缩 WAV（`STORAGE_TYPE_RAW`），
移植版是 zlib 压缩，两者条目数不同（台版 pilota 180 条、移植版 176 条），
看起来"结构错位"。但逐条核对后确认可以安全整体替换：

- 两边 `radio.csv`（在 `misc.fst` 里，zlib 压缩）**逐字节完全一致**——
  `messageMapping` 定义的语音索引语义相同，最大映射到 40（+style/callsign 约 42）。
- 该索引范围内两版 pak 都有语音条目，台版条目时长更长（中文配音特征）。
- 引擎 `packet.cpp` 原生支持 `STORAGE_TYPE_RAW`，台版 pak 头 `FEEDFACE` +
  偏移表格式一致，`afterOpen`/`seekPacket` 无需改动。
- 34 个 pak 名单两版完全相同；`noise.pak` 本来就一样。

**操作**：把台版 `data/sound/*.pak`（除 noise，两版相同）覆盖到交付包，
不动任务 / `fst` / UI。散装 wav 已是台版，保持不变。

**验证**（本地跑，不靠截图）：繁中 `-uismoke
mainmenu,singlemission,briefing,mechbay,pilotready,mission` 五个屏幕全过，
日志无任何 packet/checksum/out-of-range 错误；最后 FAIL 是烟测脚本没配机甲
导致出击按钮禁用，与 pak 无关。包重新打包 727 文件、CRC 通过、无 options.cfg。

## 13. 修复：战争大百科里的"大付也七"式乱码（2026-12-11）

玩家反馈百科界面出现"大付也七"这类无意义汉字。全盘搜索这些字的
UTF-8/GBK/Big5/UTF-16 字节**均为 0 命中**——它们不是文本，而是渲染时
**字形槽错位**画出来的。

**根因**（本地插桩 + 离线模拟抓到铁证）：中文模式用运行时图集
`zhBuildRuntimeAtlas`，槽位紧凑排布 = `[ASCII 32..126][字表 CJK 按码点排序]`，
只有 CJK 半区在 `cp_map_` 里，ASCII 靠固定 `c-32` 算槽。但 `gosFont::glyphIndex`
对 `cp_map_` 未命中的字符无条件走老烘焙字体的回退 `pos = c - start_glyph_(32)`。
原始烘焙字体码点从 32 连续排布，这个回退是对的；紧凑 CJK 图集却会把任何
字典外的码点（例如 `U+009E`、`U+00B5`、`U+01F4` —— 来自字表覆盖不到的
cp1252 垃圾字符串）算成 `c-32`，正好落进某个不相干的中文字形槽：

- `U+01F4 - 32 = 468` → 槽 468 是"大"
- `U+00B5 - 32 = 149` → "付"，`U+009E - 32 = 126` → "也"，`U+008B - 32 = 107` → "七"

**修复**（`gameos_graphics.cpp` 的 `glyphIndex`）：带 `cp_map_` 的图集只信
精确映射——ASCII（32..126）仍用 `c-32`（它们恒在槽 0..94），其它字符必须
命中 `cp_map_`，否则返回 -1（落到空白字形 slot 0）。无 `cp_map_` 的原始字体
逻辑完全不变。插桩已移除。

**验证**：插桩统计修复前百科一次 walk 有 1009 次字典外字符落到错字槽；
修复后 ASCII 与字典内汉字映射不变、垃圾码点全部返回 -1。繁中/简中/英文
三模式 `-uismoke` 全过（EXIT=0），无 packet/assert 错误。交付包重新打包
727 文件、CRC 通过、exe 与编译产物 MD5 一致。

## 14. 修复：大规模缺字「中型自動□□□□ / 增程雷射□□」（2026-12-11）

玩家反馈 V3 里百科/武器名出现成片空白（"中型自動****"、"增程粒子*****"、
"大*****增程雷射"），不确定缺什么字，看起来就是空的。

**根因**（全程离线模拟，未启动游戏）：`zhBuildRuntimeAtlas` 的字形码点集来自
`zhCollectDictionaryCodepoints`，它只扫描当前一个字表文件（`MC2_ZH_FILE` /
`MC2_ZH`）。但两个字表互不包含：

- `zh_tw.txt` 有约 670 个 `zh_cn.txt` 没有的繁体字（內/彈/藥/員/運/輸/機/
  擊/際/興/與/滅/強/體/佈…）；
- `zh_cn.txt` 有约 636 个 `zh_tw.txt` 没有的简体字。

游戏数据里的一些单位/武器名串（尤其战争百科）保留繁体写法。用简中字表建
图集时这些繁体码点不在 `cp_map_` 里；而第 13 节修复后 `glyphIndex` 对未命中
码点返回 -1，`getGlyphMetrics` 回落到 slot 0（空格），于是**这些字完全不画
出来**——表现就是成片空白。诊断版 `work/zhdiag.log` 的 `bytes=` 解码出的
缺字（星/內/中/大/彈/人/佈/攻/增/強）也都能被这条链路解释。

**修复**（`gameos_graphics.cpp`）：把码点收集拆成 `zhScanTableFile()`，并在
`zhCollectDictionaryCodepoints()` 里**合并 zh_cn.txt + zh_tw.txt 的码点并集**
（外加 `MC2_ZH_FILE` 指定的文件）。`MC2_ZH_FILE` 仍决定用哪张表提供*文本*，
但不再限制*字形覆盖*。图集约 2462 个码点 / 2048x1248；纹理尺寸、ASCII 槽位、
`cp_map_` 精确映射规则均不变，第 13 节的乱码修复不受影响。

**离线验证**（`work/sim_glyph_missing.py`，精确复现 zhUtf8Next → cps 收集 →
cp_map_ → glyphIndex）：
- 合并前：两表互缺 670 / 636 码点，"中型自動砲"在简中图集缺"動"、"彈藥庫"
  整段空白、"人員運輸機"缺 3 字；
- 合并后：用户报告的全部字符串、诊断日志 11 个缺字、两字表全部 3763 条文本，
  未映射码点均为 **0**；
- 新 exe 已编译（MD5 6e8e7d6d96fca2b80c811dc7e82f3c66），未启动游戏。

按用户要求未启动游戏，交付 V4 由测试人员手动确认。

## 15. 修复：缺字再次反馈 + 字体缺失根因 + UTF-8 健壮性（2026-12-12）

V4 合并码点后玩家仍反馈"中型自動****/增程雷射****"缺字。离线用三种独立方法
（源码审查、PIL、真实 SDL2_ttf）验证当前源码逻辑均能正确渲染这些字，说明静态
逻辑无缺字；因此本轮针对"验证与实测不符"的两个真实脆弱点加固：

1. **字体缺失导致整张中文图集构建失败**（最可能的实测根因）：原代码硬编码
   `C:/Windows/Fonts/msyhbd.ttc`，一旦测试机没有该字体，`TTF_OpenFont` 失败后
   静默回退到英文 .glyph 图集，所有中文变空白——表现正是"大规模缺字"。
   现改为依次探测候选字体：MC2_ZH_FONT 覆盖 > msyhbd.ttc > msyh.ttc >
   simhei.ttf > simsun.ttc > mingliub.ttc(新細明體) > msjh.ttc，任一成功即用。

2. **zhUtf8Next 不校验续字节**：坏字节（如"砲" E7 A0 B2 末字节损坏为 3F）
   会被 naive &0x3F 解成字典外假码点 U+783F/U+7CFF（旧诊断日志里那批假码点
   的来源），落到 slot 0 变空白。现完整校验 UTF-8 序列（含 overlong/surrogate
   拒绝），非法序列消耗 1 字节返回 U+FFFD，不再污染后续字符。U+FFFD 已加入
   图集码点，字典外码点回退到可见"?"框而非完全空白。

3. **运行时诊断**（供测试人员日志自证版本与根因）：字体加载打印
   `ZH_BUILD_V5 font=... px=... cps=... built=1`；每个未映射码点打印一次
   `ZH_MISS: unmapped codepoint U+XXXX`。日志走 stderr 进 run_*.log。

离线验证：坏字节 E7 A0 3F / E7 B3 3F / E5 BA 3F 均 -> U+FFFD slot=2462
（可见占位框，非空白）；用户报告字符串逐码点命中；新 exe MD5
9d788c2ce6484553f2f1d16f681f4f1f。按用户要求未启动游戏，交付测试人员手动确认。

## 16. 修复：战争大百科繁体乱码「彈藥□□？/人員運輸□□？」（2026-12-13，真正根因）

测试人员发来 3 张繁体大百科截图：组件/武器名列表整列出现
"彈藥□□？"、"人員運輸□□？"、"發電□□？"、"吉普□□？"、"佈雷□□？"、
"小型燃料□□？"、"感應器塔□□？"、"廣□□型長程飛彈車" 等，规律是**每个字符串最后一个
汉字变成两个方框+问号**。

**真正根因（本地用真实 Win32 API 复现，未启动游戏）**：
这些名称在 `Mechlopedia::WeaponScreen::begin()` 等处显示前会调用
`EString::MakeUpper()`（mechlopedia.cpp:337/359/496/599/756/784/961/1143/1192）。
`MakeUpper()` -> `KToUpper` -> **Win32 `CharUpperA`**。该函数用系统 ANSI 代码页
（ACP）把字符串当 DBCS 处理，而我们的文本是 UTF-8。逐字节转换时，UTF-8 三字节汉字
的**末字节被改写成 0x3F ('?')**：

  庫 e5 ba ab -> CharUpperA -> e5 ba 3f -> zhUtf8Next(严格校验) -> U+FFFD,U+FFFD,'?'
  => 显示为 "□□？"

用 Python ctypes 直接调用系统 `CharUpperA` 验证：18 个测试词中 13 个末字节被改成 3F，
与截图逐字对应。这也解释了历史上同一批字从「大付也七」乱码（旧 glyphIndex 回退）
-> V4 空白（glyphIndex 返回 -1）-> V5 □□？（U+FFFD 可见化）的演变——**都是这同一处
字符串损坏，之前几轮都在渲染层修症状，没找到源头**。

**修复**（最小改动）：在 `mclib/estring.cpp` 与 `mclib/echarstring.cpp` 的非 UNICODE
分支，把 `KToUpper`/`KToLower` 从 `CharUpper`/`CharLower` 改为 UTF-8 安全的
`zhAsciiUpper`/`zhAsciiLower`：只转换 ASCII a-z/A-Z，所有 >=0x80 的字节原样保留。
英文大写功能不变。

**离线验证**（`tools_zh/verify_makeupper.py`，调用真实 CharUpperA 对比修复前后）：
修复前 13/18 字符串损坏，修复后 0/18；英文 MakeUpper 仍正确。新 exe MD5
5937975edc8f0e8c18e4b3ec25e257c5。按用户要求未启动游戏，交付测试人员手动确认。

## 17. 修复：长文章折行末字变方框 □（2026-12-13）

测试人员发来 2 张繁体传记长文截图：每一折行行末、每个空行处多出一个方框
□（U+FFFD），如"享有盛名。□"、"場指□/揮官"、"聯□/盟"。

**根因**（离线精确复刻 findTextBreak + drawText 绘制循环定位，未启动游戏）：
`findTextBreak()` 遇到 `\n` 时执行 `pos++; break;`，返回的字节跨度**包含了换行符本身**。
`drawText` 的绘制循环 `while(char_byte < num_chars)` 会把这段范围里所有码点都画成
字形，包括末尾 `\n`（cp=10）。`glyphIndex(10)` 不在 cp_map_、也不在 ASCII 32..126，
落到 U+FFFD 回退 -> 画成可见方框。于是每次折行（含段落空行）行尾都多一个 □。

**修复**（`gameos_graphics.cpp` drawText 绘制循环）：`zhUtf8Next` 之后、取字形之前，
若 `cp < 32`（`\n`/`\r`/`\t` 等控制字符）则 `continue`——字节已被 char_byte 消耗，
但不生成四边形、不推进 x。空格(32)不受影响。

**离线验证**（`tools_zh/verify_wrap_fix.py`，用截图真实段落）：
修复前每段行尾画出 1~2 个换行符 -> 同数量 □；修复后 0 个，末字符恢复为正确标点
（。/，）。新 exe MD5 见提交。按用户要求未启动游戏。
