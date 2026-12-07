# 操作方法

## 菜单

主页为 START、HELP、DEMO CENTER。DEMO CENTER 按顺序提供 BASIC DEMO、BITBLT TEST、ALPHA COLORPLAY、ALPHA SHOWCASE、MAIN 1 STRESS、BOSS STRESS、PURE STRESS。

| 场景 | 按键 | 作用 |
|---|---|---|
| 普通菜单 | 方向键／X／O | 选择／确认／返回 |
| 正常游戏 | 方向键或左摇杆 | 移动 |
| 正常游戏 | X | 射击 |
| 正常游戏 | L2 | 慢速移动 |
| 正常游戏 | O或R2 | Bomb |
| 游戏与压测 | START | 暂停菜单 |
| BASIC DEMO | KEY0 | CPU/HW切换 |
| BASIC DEMO | KEY1 | 32／64／128／256精灵数量 |
| BITBLT TEST | 左右或X | Fill／Copy／Fill And Copy |
| BITBLT TEST | 上／下 | CPU16／CPU OPT |
| BITBLT TEST | KEY0／KEY1 | CPU/HW／矩形尺寸 |
| ALPHA COLORPLAY | KEY0 | 本页CPU参考／HW操作切换 |
| 游戏与压测 | KEY0 | 全局实时Alpha CPU/HW |
| 压测 | 左／右 | 每次减少／增加8架额外敌机 |
| 压测 | 上／下 | 切换额外弹幕样式 |
| 压测 | X | 重置场景 |

板载 KEY0、KEY1 与 PS2 手柄为两条输入通路。BITBLT 页的 CPU16 使用普通16位读写，CPU OPT 使用优化实现，两者均工作在250MHz。

## Alpha展示

ALPHA COLORPLAY 同屏显示Copy、ColorKey、Alpha 0／128／255以及颜色键与Alpha的组合。进入时使用CPU参考，KEY0切换本页CPU/HW操作路径，O返回。上方 `OPS CPU REF`／`OPS HW` 标识当前路径；`CPU OPS` 是CPU完成的矩形操作数，`START WRITES` 是硬件START寄存器写入次数，`DONE` 是已确认完成的硬件任务数。每帧执行32个矩形操作，计数在本页持续累加；切换路径或重新进入本页时清零。HW路径下可观察START和DONE增加，CPU路径下可观察CPU OPS增加。背景和文字由CPU绘制。本页切换独立于游戏与压测的全局Alpha选项。

ALPHA SHOWCASE 以大棋盘和飞机展示颜色键去背及渐透明：X切去背并进入手动，左右按32调整Alpha，START切换自动，O返回；自动周期12秒。

## 压测

MAIN 1 STRESS、BOSS STRESS 保留关卡内容和无敌自机，额外敌机配置上限256；PURE STRESS 配置上限384，内容为额外敌机与弹幕。

样式顺序为 ORB、TEARDROP、NEEDLE、DIAMOND、TYPE10、LASER、ORB A128 KEY。从默认 ORB 按上键一次可选联合混合圆弹。该圆弹固定 Alpha=128、颜色键=0xF81F；KEY0切换CPU/HW混合后端，默认HW。

压测暂停菜单为 RESUME、BULLET STATS、QUIT。正常游戏暂停菜单提供 INVINCIBLE 开关，开启后显示青色护罩。

## 画面读数

| 显示项 | 含义 |
|---|---|
| RENDER | 按累计绘制耗时计算的FPS |
| PRESENT | 实际完成呈现的FPS |
| LOGIC HZ | 按墙钟完成的逻辑步频率 |
| LOGIC／DRAW／WAIT | 每呈现帧的互斥阶段耗时 |
| MAX GAP | 当前游戏会话重置以来的最大呈现间隔，包含当前等待间隔 |
| A HW x/y | 上一完成帧Alpha任务提交／完成数 |
| A CPU PX | 上一完成帧CPU混合像素数 |
| BULLETS | 敌弹池活动数量，包含额外压力弹幕 |
| MY.SHOTS | 活动自机弹 |
| PICKUPS | 全部活动可拾取物 |
| TOTAL | 敌弹、激光、自机弹、拾取物和敌机合计 |
| MIN／MAX | 可见敌弹、自机弹、拾取物的画布尺寸极值 |

游戏与压测的PRESENT、LOGIC HZ及阶段耗时使用最近完整1秒窗口，约每200毫秒更新；RENDER使用独立的绘制耗时累计窗口。切换Alpha CPU/HW、改变敌机数量或弹幕样式后，至少等待2秒再记录读数。MAX GAP按当前会话累计；上述参数切换会保留该峰值。

正式对比固定场景、敌机数量、弹幕样式及统计开关，CPU/HW分别重置场景后，在相同逻辑时刻和相同观测时长记录。压测按X重置会保留数量、样式和全局Alpha后端，并重置当前会话的MAX GAP；该值包含重置后的预热与观测时段。BASIC DEMO和BITBLT TEST按页面的1秒预热、10秒测量流程，待结果槽更新后读取。计时定义见[性能与资源](PERFORMANCE.md)。

尺寸明细通过暂停菜单启用，按敌方弹幕的宽×高显示数量，每页8行，每2秒翻页。新圆弹的统计画布为16×16。
