# 赛博鱼缸 CyberAquarium

基于 **微雪 ESP32-S3-Touch-LCD-1.54**（带电池包和喇叭）+ **30mm 分光棱镜** 的桌面赛博鱼缸。
鱼缸引擎移植自 [PanXingcheng01/cyber-aquarium](https://github.com/PanXingcheng01/cyber-aquarium)：24×18 字符网格、小丑/胆小/好奇/被动 4 种行为原型，在 12 种经典鱼形基础上扩展出发光水母、热带神仙鱼、发光灯笼鱼、蝴蝶鱼、小海马共 17 种鱼（含饥饿/追逐/睡觉/摸鱼/逗螃蟹等完整行为；鱼身与基础字符为 1px 细线手绘/常规体字形，水母与灯笼鱼带呼吸脉动光晕）。

鱼缸支持两种画面风格，在手机控制台「控制 → 画面风格」或串口 `k` 随时切换（立即生效并存入 NVS，手机控制台「鱼缸」页的品种与图标会同步切换，卡通精灵模式按 `assets/cartoon` 的素材名显示 13 种卡通鱼并直接使用素材原图图标）：
- **ASCII 字符画**：经典细线字符鱼（`><(((o>`）+ 线描水草
- **卡通精灵**：由 `assets/cartoon/` 的透明底 PNG 离线形变成 8 帧循环动画——鱼摇头摆尾、水母伞盖脉动+触手舞动、魔鬼鱼扇翼、海马摇晃、螃蟹交替迈腿+开合钳子、水草1~4随流摇摆，底部再铺一层薄薄的暖沙 RGB(218,147,103)（13 种鱼图对应 17 个品种，部分品种共用贴图）

- 双击棱镜 **喂食**（在点到的位置撒食，鱼会冲过来抢）
- 左右 **倾斜切页**：鱼缸 → 状态 → 天气 → 时间 → 电量 → 网络
- **实时合成音效**：冒泡、落水、吃食、鱼窜动水流、螃蟹夹手、爱心、切页提示音 + 环境水声
- 联网后自动 NTP 对时、Open-Meteo 天气，手机网页远程控制；断网/断电期间按离线速率扣减饱食度

---

## 效果预览

| ASCII 字符画 | 卡通精灵 |
| :---: | :---: |
| ![ASCII 字符画风格鱼缸动画](docs/preview-ascii.gif) | ![卡通精灵风格鱼缸动画](docs/preview-cartoon.gif) |

**屏幕页面 · 卡通精灵风格**（鱼缸 / 状态 / 天气 / 时间 / 电量 / 网络）

![屏幕页面 · 卡通精灵风格](docs/screens-main.png)

**屏幕页面 · ASCII 字符画风格**（鱼缸 / 状态 / 天气）

![屏幕页面 · ASCII 字符画风格](docs/screens-ascii.png)

**手机控制台**

| 鱼缸 | 控制 | 网络 | 系统 |
| :---: | :---: | :---: | :---: |
| <img src="docs/console-tank.png" width="200" alt="手机控制台 · 鱼缸"> | <img src="docs/console-ctl.png" width="200" alt="手机控制台 · 控制"> | <img src="docs/console-net.png" width="200" alt="手机控制台 · 网络"> | <img src="docs/console-sys.png" width="200" alt="手机控制台 · 系统"> |

---

## 硬件与摆放

| 部件 | 说明 |
| --- | --- |
| 主控屏 | 微雪 ESP32-S3-Touch-LCD-1.54（ST7789 240×240、CST816 触摸、QMI8658 六轴、ES8311 + 喇叭、电池接口） |
| 棱镜 | 30mm 立方体分光棱镜，放在屏幕上方 |
| 供电 | USB 或电池包（电池供电时 PWR 长按可真正断电） |

不放棱镜直接看屏幕时默认 `0`（正常方向）。放上 30mm 分光棱镜（屏幕朝上、45° 斜面朝向自己）通常需要改成 `2`（上下翻转）。
方向不对时，长按 **PLUS**（或网页 / 串口 `x`）在 4 种方向间循环：正常 / 左右镜像 / 上下翻转 / 旋转 180°，满意后自动存入 NVS。触摸坐标会跟着方向自动逆映射。

---

## 操作说明

### 棱镜触摸

| 手势 | 作用 |
| --- | --- |
| **双击** | 喂食：在双击位置撒 1~3 颗鱼食；点在鱼缸外则落到水面中间。在任何信息页双击也会先切回鱼缸 |
| 单击 | 延迟 320ms 判定：点到鱼 = 吓跑，点到螃蟹 = 被夹；空白水面无效 |
| 按住 | 按住不动 = 摸鱼（会冒爱心）；按住拖动 = 光标吸引鱼群、逗螃蟹 |
| 信息页单击 | 回到鱼缸页（电量页底部音量条、状态页 `<` / `>` 按钮除外） |
| 左右滑动 | 切页：左滑下一页，右滑上一页（鱼缸页也能滑） |
| 电量页拖动底部音量条 | 实时调节音量（松手保存并提示 `音量 xx%`），不会切回鱼缸 |
| 状态页点击 `<` / `>` | 切换查看上一条 / 下一条小鱼的饱食度（循环，鱼数为 0 时无效；下半屏左 / 右半区整片可点，不会切回鱼缸） |

### 按键

| 按键 | 短按 | 长按 |
| --- | --- | --- |
| **PLUS**（GPIO4） | 在水面撒一把（12 颗）；**电量页：音量 +5%** | ≥1.2s：切换棱镜画面方向 |
| **MINUS**（GPIO0/BOOT） | 下一页（循环切换：鱼缸 → 状态 → 天气 → 时间 → 电量 → 网络 → 鱼缸） | ≥1.2s：声音开 / 关 |
| **PWR**（GPIO5） | — | ≥1.5s：保存存档与设置并关机 |

### 倾斜切页

把板子立起来（屏幕朝向棱镜/自己）之后：
- 开机后立稳约 0.4 秒自动记录“基准角度”，之后**右倾超过 27°** 切到下一页，**左倾超过 27°** 切到上一页；回正到 12° 以内才能再次触发，冷却 900ms。
- 每次切页会搅动一下水、播放上行/下行提示音并弹出页面名。
- 如果方向相反或轴不对，改 [include/config.h](include/config.h) 里的 `kImuTiltSign` / `kImuSwapXY`；串口输入 `t` 可打开 IMU 实时角度输出用于校准。

### 页面

1. **鱼缸**：两种风格可切换——ASCII 字符画（`><(((o>` 细线字符鱼、水草、沙床、螃蟹）或卡通精灵（同套行为逻辑，彩色插画动画、水草1~4与薄底沙）；顶部状态栏左侧显示 `SAT AVG xx%`（整缸平均饱食度，颜色跟最饿的鱼：正常亮青 / <40% 琥珀 / <15% 红），右侧显示 `鱼数/8`（容量上限 8 条）
2. **状态**：上方大号显示整缸平均饱食度（颜色同样按 <40% 琥珀 / <15% 红分级）；下方显示当前小鱼的品种名、饱食度百分比、进度条与序号（`1/3`），左右两侧 `<` / `>` 按钮切换上一条 / 下一条小鱼（循环）；空缸时提示“鱼缸里还没有鱼”
3. **天气**：卡通精灵风格显示彩色卡通天气图标（晴/月/少云/少云夜/阴/雾/雨/雪/雷，64×64），ASCII 字符画风格保留 2 倍放大的 ASCII 图标；大号温度、体感/湿度/风速、城市与更新时间；未配网时显示配网热点与密码提示
4. **时间**：大号 HH:MM、秒进度条、年月日星期、NTP 状态
5. **电量**：大号百分比、分段电池条（充电时高光扫动）、充电中/电池供电/外接电源、电压、WiFi 信号、底部音量滑块（点/拖动或 PLUS 短按 +5%）
6. **网络**：当前网络状态（已连接 / 正在连接网络… / 配网模式 / 网络已关闭，带状态灯）、WiFi 名称（配网模式显示配网热点）、IP 地址、信号强度柱与 dBm；配网模式底部提示热点密码

夜间 22:00–07:00 自动把背光降到设置值的 55%。

---

## 声音

ES8311 + I2S（22050Hz，核心 0 独立任务）：

- 环境声：内嵌实录水泡冒泡声循环（`assets/water-bubbling.mp3` 解码为 `src/board/bubble_pcm.c`，首尾交叉淡化无缝循环）
- 气泡破：从同一段实录冒泡声中随机截取一小段播放
- 鱼食落水 / 搅水：低通噪声 + 低沉扑通
- 吃食：含糊短促的“啵”
- 鱼窜动 / 受惊：低通带噪声扫频（水流声）
- 螃蟹夹手：闷闷的短“噗”
- 摸鱼爱心：温暖低五度双音
- 切页：三颗柔和水滴音（上行 / 下行）

合成音效使用圆滑钟形包络和低通滤波，偏柔和的“水里咕噜”质感；实录冒泡声保持原样，只做整体限幅。

默认音量 **15%**（总增益 `kMaster = 0.60`，NVS 键 `vol4` 会覆盖旧固件保存的音量）。调节方式：
- **电量页底部滑块**：点按或拖动，松手保存并弹出 `音量 xx%`
- **电量页 PLUS 短按**：每次 +5%（长按仍为画面翻转）
- **手机网页控制台**：音量滑块（步进 5%）
- **串口**：`+` / `=` 加 5%，`-` 减 5%，`v` 查询当前音量

---

## 配网与手机控制台

1. 首次开机（或没有保存过 WiFi）自动进入配网：热点 **`CyberTank-XXXX`**，密码 **`12345678`**。
2. 手机连接该热点，强制门户会自动弹出（或手动打开 `http://192.168.4.1/`）。
3. 选择扫描到的 WiFi（或手填名称）、输入密码、选择天气城市，保存后设备重启并连接。
4. 之后手机/电脑与鱼缸在同一 WiFi 下，浏览器打开鱼缸 IP（或 `http://cybertank.local`）即可进入手机端控制台，底部四个标签页：

| 标签页 | 功能 |
| --- | --- |
| **鱼缸** | 投喂一把 / 搅水 / 换水 / 换景；选择品种（或随机）并设置数量投放小鱼（鱼缸上限 8 条；ASCII 风格为 17 种字符鱼，卡通精灵风格按 `assets/cartoon` 素材显示 13 种卡通鱼：小丑鱼、斑马鱼、黄天使、蓝天使、青天使、神仙鱼、紫灯鱼、蓝灯鱼、蝴蝶鱼、金鱼、魔鬼鱼、水母、海马，控制台直接显示素材原图图标）；按品种查看鱼群与饱食度，单条或全部放生（至少保留 1 条鱼）；鱼缸概览和居民列表同时显示常驻的螃蟹（不可放生） |
| **控制** | 音量滑块（±5% 与声音开关）、屏幕亮度滑块、棱镜模式开关（一键上下翻转）与 4 种画面方向、画面风格切换（ASCII 字符画 / 卡通精灵，手机控制台「鱼缸」页的品种与鱼群图标同步切换）、切换屏幕页面（上一页 / 下一页 / 指定页） |
| **网络** | 查看当前 WiFi、IP、信号强度与城市；扫描附近 WiFi、修改 WiFi / 密码 / 城市并保存重启；清除 WiFi 进入配网热点 |
| **系统** | 电池百分比 / 电压 / 充放电状态、小鱼数量与饱食度、当前页面、时间与天气、固件版本、重启原因、运行时间、空闲内存 / PSRAM / Flash、芯片与 MAC 地址 |

> 修改 WiFi 时密码留空且名称不变会沿用已保存密码（只改城市即可直接保存）。更换到其他 WiFi 后设备 IP 可能变化，可访问 `http://cybertank.local`；连不上新网络时设备会自动开启配网热点。

网页接口 `GET /api?cmd=...` 支持：`feed` / `stir` / `clear` / `rescape`、`prev` / `next` / `page&v=0..5`（0 鱼缸 / 1 状态 / 2 天气 / 3 时间 / 4 电量 / 5 网络）、`fishadd&v=品种&n=数量`（`v=-1` 随机）/ `fishrelease&v=品种&n=数量`、`vol&v=` / `snd&v=0|1`、`bright&v=`、`tr&v=0..3`（棱镜画面方向）、`style&v=0|1`（0 ASCII / 1 卡通）、`resetwifi`；`GET /scan` 返回扫描到的 WiFi 列表（含信号强度）。

时间用 NTP（aliyun / cloudflare，CST-8）；天气用 Open-Meteo（免 key），每 30 分钟刷新，失败 20 秒重试。
重启联上 NTP 后，会根据存档里的时间戳按离线速率（正常的 0.1 倍，约每小时 -2%，单次最多 -60%）补扣饥饿。

> 字库里的汉字是预生成的（[tools/gen_font.py](tools/gen_font.py)），新增 UI 文案时把用到的汉字加进脚本里的 `CJK` 再重新生成即可，缺字会显示为 `?`。

---

## 串口调试（115200）

上电后串口（USB CDC）接受单字符命令：

| 键 | 作用 |
| --- | --- |
| `1` `2` `3` `4` `5` `6` | 直接切到 鱼缸 / 状态 / 天气 / 时间 / 电量 / 网络 |
| `n` / `p` | 下一页 / 上一页 |
| `f` | 撒一把鱼食 |
| `a` / `r` | 加一条鱼 / 减一条鱼 |
| `q` / `e` / `w` | 换水 / 换景 / 搅水 |
| `c` | 在屏幕中心单击（吓鱼/逗螃蟹） |
| `x` | 循环切换画面翻转方向 |
| `k` | 切换鱼缸画面风格（ASCII 字符画 / 卡通精灵） |
| `s` | 声音开/关 |
| `+` / `-` | 音量 +5% / -5%（`=` 同 `+`） |
| `v` | 查询当前音量 |
| `t` | IMU 调试输出（原始三轴、角度、基准、armed 状态） |
| `i` | 打印完整状态（页/鱼/饱食/电量/网络/天气/内存） |
| `h` | 帮助 |

---

## 编译与烧录

需要 Windows + Python 3.12 + PlatformIO（pioarduino 平台，core 3.x / ESP-IDF 5.5）。
仓库自带包装脚本 `tools\pio.cmd`（清掉 Git Bash 的 `MSYSTEM`、把 PlatformIO 核心放短路径 `D:\pio`）。

```bat
tools\pio.cmd run                        :: 编译
tools\pio.cmd run -t upload              :: USB 烧录（按住 BOOT 再插线可强制进下载模式）
tools\pio.cmd device monitor             :: 串口日志
```

### 免编译一键烧录工具（给新板子用）

```bat
python tools\make_flasher.py             :: 生成 release\CyberAquarium-flasher\ 与 zip
```

把 `release\CyberAquarium-flasher\` 文件夹（或同名 zip）拷到任意 Windows 电脑，按住 BOOT 插线后双击 `一键烧录.cmd`，选串口点「开始烧录」即可，无需安装 Python / PlatformIO。工具内含官方 esptool v5.7.0 独立版与当前固件，只写 bootloader / 分区表 / 主程序（0x0 / 0x8000 / 0x20000），不清 NVS（保留已配网的 Wi-Fi 和设置）。仅适用于同款微雪 ESP32-S3-Touch-LCD-1.54（16MB Flash + 8MB PSRAM）。

### 宿主机预览（不用开发板就能改画面）

核心渲染与硬件无关，可编译成 Windows 程序输出 PNG 检查：

```bash
g++ -O2 -std=gnu++17 -Iinclude -Isrc tools/preview/main.cpp \
    src/core/gfx.cpp src/core/ascii_tank.cpp src/core/cartoon.cpp src/core/cartoon_assets.cpp \
    src/core/pages.cpp src/core/weather_icons.cpp src/core/weather_icons_assets.cpp \
    src/core/font_gen.c -o build/preview.exe
python tools/preview.py tank    # -> build/tank_sheet.png（ASCII 风格）
python tools/preview.py pages   # -> build/pages_sheet.png（含配网/未对时/低电量/雨雪/网络配网等状态）
python tools/preview.py wipe    # 切页过渡
python tools/preview.py fish    # 各鱼种/配色近景
python tools/preview.py anim    # 鱼缸动画 -> build/tank_anim.gif
python tools/preview.py cartoonanim  # 卡通风格鱼缸动画 -> build/cartoon_anim.gif
```

### 重新生成字库 / 卡通素材 / 冒泡音频

```bash
python tools/gen_font.py          # 需要 Pillow 与系统字体 msyhbd.ttc / consolab.ttf
python tools/build_cartoon.py     # assets/cartoon/*.png -> 逐帧形变 + src/core/cartoon_assets.cpp + build/cartoon_preview/
python tools/gen_weather_icons.py # 卡通天气图标 -> src/core/weather_icons_assets.cpp + build/weather_icons_preview.png
python tools/gen_bubble_audio.py  # 需要 miniaudio；assets/water-bubbling.mp3 -> src/board/bubble_pcm.c
```

---

## 目录结构

```
include/board_pins.h       板载引脚
include/config.h           可调参数（翻转默认值、帧率、倾斜阈值、夜间、AP 前缀）
src/core/gfx.{h,cpp}       240x240 RGB565 软件画布：混合/渐变、圆角框、位图文字、网格字形、画面变换
src/core/font_gen.{h,c}    自动生成字库（GRID_FONT 9x12 + FONT_UI/UI_L/TITLE/BIG）
src/core/ascii_tank.{h,cpp} 字符网格鱼缸引擎（行为 + 渲染，移植自参考仓库；同时负责卡通模式绘制）
src/core/cartoon.{h,cpp}   卡通精灵绘制（32 色 + 3bit alpha，水平翻转/亮度/裁剪）
src/core/cartoon_assets.cpp 脚本生成的卡通精灵帧数据（约 413 KB）
src/core/weather_icons.{h,cpp} 卡通天气图标绘制（32 色 + 3bit alpha）
src/core/weather_icons_assets.cpp 脚本生成的卡通天气图标数据（约 36 KB）
src/core/console_icons.{h,cpp} 手机控制台卡通品种图标（PNG，脚本生成）
src/core/pages.{h,cpp}     状态/天气/时间/电量/网络页、切页过渡、toast
src/board/display.*        ST7789（GFX Library）+ 背光 PWM
src/board/touch.*          CST816 触摸（SensorLib）
src/board/imu.*            QMI8658 加速度计（SensorLib）
src/board/buttons.*        三按键消抖
src/board/power.*          电池 ADC / 充电检测 / BAT_EN
src/board/audio.*          ES8311 + I2S 音频输出（实录冒泡循环 + 合成音效）
src/board/bubble_pcm.*     内嵌的实录冒泡声 PCM（脚本生成）
assets/water-bubbling.mp3  冒泡环境声源文件
assets/cartoon/*.png       卡通风格素材（透明底 PNG：鱼/水母/海马/螃蟹/水草1~4）
docs/                      README 预览动图与界面截图
src/board/settings.*       NVS 设置与鱼缸存档
src/board/net.*            WiFi 配网门户 / 手机控制台网页 / NTP / Open-Meteo（FreeRTOS 任务）
src/board/es8311/          ES8311 驱动
src/main.cpp               主循环：手势/按键/倾斜状态机、渲染、推屏、存档
tools/gen_font.py          字库生成脚本
tools/build_cartoon.py     卡通素材形变动画 + 打包脚本
tools/gen_weather_icons.py 卡通天气图标生成脚本
tools/gen_console_icons.py 手机控制台品种图标生成脚本
tools/make_flasher.py + tools/flasher/ 免编译一键烧录工具打包脚本与界面模板
tools/preview/ + preview.py 宿主机预览
tools/pio.cmd              PlatformIO 包装脚本
```

## 致谢

- 行为模型与字符渲染：[PanXingcheng01/cyber-aquarium](https://github.com/PanXingcheng01/cyber-aquarium)
- 屏幕/触摸/IMU/声卡驱动：微雪 ESP32-S3-Touch-LCD-1.54 官方示例、lewisxhe/SensorLib、moononournation/GFX Library for Arduino
