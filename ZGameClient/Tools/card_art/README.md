# 卡牌高清贴图

游戏直接读取 `Content/B/card_hd` 下的 256 × 256 透明 PNG 和注册信息 `layout.json`。主卡面、换卡对比、详情和对局内的头像共用这套贴图。战斗场景使用独立的战场序列帧。新兵种尚未配置高清图或某一帧丢失时，整段回退到原有待机序列。

## 原稿与导出

- 死神 2011 属于 `neutralUnits`。特殊牌和 GM 面板从 `card_hd/2011` 共用六张透明待机图。按战场选帧序号从 `idle.gif` 直接导出，在本目录运行 `node portraits.cjs 2011 && node layout.cjs`。悬浮首帧高于投影采样带时，用整组最低姿势定影子，六帧保持固定窗口。

- `portraits.cjs` 读取步兵、枪兵和骑兵的原始序列。死亡骑士和黑暗统领用各自 `animation_source_registered/source.json` 中的待机帧号直接从 `idle.gif` 取透明画面。重建两阶立绘时运行 `node portraits.cjs 2007 2007_v2 && node layout.cjs`。使用视频的兵种按各自动作清单的采样点取帧。每套待机共用一个取景框。
- 死灵法师与死灵教主从各自的 `idle.mp4` 和 `animation_source_registered/source.json` 读取待机画面，分别处理绿底和白底。重抽战场待机并导表后，在本目录运行 `node portraits.cjs 2006 2006_v2 && node layout.cjs`，再运行 `npm run review`。卡牌清单帧数须与 `Landscape.json` 对应形态的待机帧数相同，否则 UE 会回退到战场小图。
- `poses.cjs` 为高清单张原稿定义分层动作。自爆兵和死士使用 `SrcTexture/character2/<兵种>/card_hd.png`。尸王使用 `SrcTexture/character2/尸王/card_hd_decay.png`，沿用丧尸腐败的人形特征，赤手、无冠、无甲。双脚固定，躯干起伏带动头部和两条手臂错时摆动。
- `layout.cjs` 测量各形态实际占用范围、足底和投影。重装骑兵、皇家骑兵、死亡骑士和黑暗统领额外导出四个蹄子的接触点。大法师和占星师从脚底向上取 6 像素，避开披风，分别为杖尖和两只靴子导出接触点。天使和炽天使用两侧靴底定位脚影，避开剑尖和下翼。
- `icons.cjs` 用矢量路径绘制卡角、属性、品质、星级、导航和货币图标。运行 `node icons.cjs attack_siege` 从矢量路径直接绘制 256 × 256 的 `SrcTexture/ui/attack_siege.png` 和 137 × 137 的游戏图。追加 `--check` 校验。战场底栏的进阶兵徽章 `icons/troop_advanced.png` 单独采用 256 × 80 透明画布，金色双上箭占用原星级行。Slate 在载入时根据透明度生成多级纹理。

在本目录执行以下命令。需要 Node.js、FFmpeg、原工程的美术素材和导出后的 `Content/B/config/Landscape.json`。若 FFmpeg 不在搜索路径，可将环境变量 `FFMPEG` 设为可执行文件的绝对路径。

```sh
npm install
npm run build
npm run review
```

仅核对已有 PNG 时运行 `npm run review`。若只改某个兵种，可运行 `node portraits.cjs 1006 1006_v2` 后运行 `node layout.cjs`。审核页位于 `Saved/Review/CardHD/index.html`，内含逐帧图与 GIF。GIF 只作预览，游戏使用带透明度的 PNG 和配表时长。

## 徒手尸王的战场动作

`npm run zombie` 用 `card_hd_decay.png` 和 `decay_rig.cjs` 生成待机 6 帧、移动 8 帧，普攻单独从 `SrcTexture/character2/尸王/attack.mp4` 抽取。只重做普攻时，在 UE 工程目录运行以下命令。需要 Python 3、NumPy、SciPy、Pillow 和 imageio-ffmpeg，也可通过 `FFMPEG` 指定解码器。两步都可追加 `--check` 校验。

```sh
python3 Tools/prepare_zombie_attack.py
node Tools/export_battle_137.cjs zombie_v2/decay
```

普攻 14 帧共 840 毫秒。原片第 69 帧（零基 68）对应动作第 5 帧的 160 毫秒。第 5 至 8 帧从同一落拳姿势取干净脚底，剥离原片地面黑圈。原片结束时尚未起身，第 9、10 帧分层转动躯干，后续用起手姿势倒序收招。`ZZombieSlam.h` 在双拳下方绘制 260 毫秒的闪光、碎石、地裂和冲击波，伤害由战斗逻辑决定。

原片索引、配准帧和时序存放在 `SrcTexture/character2/尸王/animation_source_registered/decay/`。UE 使用 `Content/B/battleunits/zombie_v2/decay/frames137`。`ArtSource/battleunits/zombie_v2/decay/` 的 256 × 256 制作帧从 343 × 343 高清配准帧按固定窗口无损裁取。保留基础丧尸、旧版尸王和瘟疫光环。

使用 `-game -ZAutoBattle -ZCheckUI -ZCheckZombieMotion -ZCaptureUI` 在 UE 演示场景中逐帧验证，添加 `-ZMobile` 可检查移动布局。之后运行 `npm run zombie:review`，从 `Saved/Review/ZombieKing/index.html` 查看原速、慢放、落拳细节与战场取样。

## 天使和炽天使的卡牌待机

在本目录运行 `npm run angel`，从 `SrcTexture/character2/天使/idle.mp4` 和 `SrcTexture/character2/炽天使/idle.mp4` 直接取帧，更新 `card_hd/1008`、`card_hd/1008_v2` 和 `layout.json`。支持环境变量 `FFMPEG`、系统 FFmpeg 和 Python 的 `imageio_ffmpeg`。

两种形态各 6 帧，时长沿用 `Landscape.json`。天使跟随 `animation_source_registered/source.json` 的待机采样点，炽天使取原片第 0、16、32、48、64、80 帧。按轮廓去掉白底和片中脚影，保留白色护甲与光环，脚影由 UE 绘制。战场使用各自的 `frames137`，无需额外导出卡牌动作包。

`npm run angel:check` 只读核对两套立绘的 PNG 和卡牌配准表。运行 `npm run review` 查看 GIF 与全部帧。

## 详情横幅

卡牌窗口读取 `Content/B/cardsbg/<场景名>.png`，详情读取 `Content/B/card_hd/cardsbg/` 下的同名图。场景名默认取 `art.backdrop`。`card_hd/cardsbg/framing.json` 的 `forms` 可按立绘目录名指定独立场景，预览切换时随立绘变化。黑暗统领（`death_knight_v2`）使用 `card-window-bg-dark-commander-hd`，基础死亡骑士沿用地牢。

`framing.json` 按场景名记录画面中心的纵向位置，0 对应原图顶部，1 对应底部。桌面横幅为 454 × 212，移动横幅为 309 × 132。Slate 等比裁切背景，宽幅原稿按横向 70% 处对齐立绘。缺少详情图时沿用卡面图。卡面直接使用高清原稿时，场景名以 `-hd` 结尾，UE 会生成多级纹理。

`ZLandscapeUI.cpp` 的 `FPaint::Detail` 将左侧 48% 留给文字、星级和升星提示，立绘占用横幅宽度的 48% 到 92% 区间。`EUnitView::Detail` 将轮廓中心与脚底中心的中点对准横幅宽度的 70% 处，偏移量受立绘区剩余空间限制。检查新立绘时，留意脚影和马蹄是否对齐，以及宽翼、盾牌是否与文字相碰。

## 运行验证

在开发版编辑器运行参数中添加 `-game -ZAutoBattle -ZCheckUI -ZCheckPortraits -ZCaptureUI`。这会用演示数据遍历所有形态，检查待机帧、卡角图标和纹理层级，并保存代表兵种的游戏画面。加 `-ZMobile` 可复测移动布局。
