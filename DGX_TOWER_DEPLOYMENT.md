# DGX Tower：显示、告警、双风扇控制和 OTA

> 本地 Git 分支 local/dgxtower-display-fan；不推送。三个产品部分：custom-offset（机械面板 V5），display-firmware（ESP32 固件），display-agent（每台 Spark 独立服务）。

## 硬件与供电
- 每台 Spark 一块微雪 ESP32-C6-LCD-1.47（非触摸），两只 80mm、12V、4-wire PWM 风扇。选用 P8 PWM PST 这类原生风扇，按实际铭牌选外置 12V 电源，留启动余量。额定功率按风扇电流及降压器负载核算，例如 0.09A×2 为 2.16W 仅代表风扇额定功率，不是整套峰值。
- 12V 直接供风扇 pin2，pin1 接 GND。一个稳定 12V→5V 降压模块给 ESP32 供电，建议 5V/1A 或更高电流余量，实际量测电压跌落；不要把 12V 接进 ESP32。ESP32 可用独立 5V USB-C 电源线，日常不需要连 Spark USB。
- 两路共地。GPIO18 输出 25 kHz，通过一个逻辑级开漏 MOSFET（例如导通参数在 2.5V 栅极电压有明确规格的 AO3400A）驱动两个风扇 pin4：GPIO18 → 100Ω→ G，G→10kΩ→GND，S→GND，D→两只风扇的 PWM 输入。风扇内部上拉，不外加5V至GPIO；默认栅极下拉，复位/断电即释放 PWM 线。确认该型号 PWM 线断开时为最高转速。两个 pin3 转速线不能短接，可只接一只的转速线做后续测速；本版仅显示 PWM 命令占空比。
- 严禁同一时刻外置 5V 与电脑 USB VBUS 直接并联；维护时断掉外置 5V 或使用经确认有电源隔离的维护线路。独立 12V 仍需正常供给风扇。软件失联、启动、过温、OTA 和 PWM API 失败尽量全速，但 MCU 硬件锁死不等同于复位，若要对持续锁死也硬件全速须独立 watchdog/门控，不能把软件保护说成硬件验证。
- 官方规格参考：https://docs.waveshare.com/ESP32-C6-LCD-1.47 、https://files.waveshare.com/wiki/ESP32-C6-LCD-1.47/1.47inch_LCD_Datasheet.pdf 、https://cdn.noctua.at/preview/media/Noctua_PWM_specifications_white_paper.pdf 、https://www.arctic.de/en/P8-PWM-PST/ 。

## 首次维护（只在备用板，先确保独立散热）
1. 每块都读 flash_id。官方页面标 4MB，但此前一块实测 ESP32-C6FH8 为 8MB；此版本仅对实际 8MB 的 C6 LCD-1.47 使用。4MB、型号不符、旧分区不符合预期均停止。读取 0x8000 处旧分区表，确认原 NVS 0x9000/0x6000；先备份完整 8MB Flash，备份放在 Git 外私密目录。
2. 先在每台 Spark 上安装独立 agent：display-agent/install.sh --spark-ip <本机Spark IPv4> --display-ip <ESP32固定IPv4>，需要 sudo。旧 sparkesp32 服务若正在使用 8787，脚本明确停止且不改它，确认维护时再手工停旧服务。无需 agent USB 串口，具体见 display-agent/README.md。
3. 两种 C6 bundle 只选与实际 USB console 对应的一个：303a:1001 → nativeusb；USB-UART → default。不要凭板卡名称猜测。先校验 SHA256SUMS，再采用 split flash_args；不要 merge_bin 或 erase_flash。推荐用户执行 tools/flash_tower.py（--help）：它自动核验8MB、旧NVS布局、分段偏移和全盘备份，最后需手工输入 FLASH。新 bootloader、partition table、ota_data_initial、app 分别 0x0 / 0x8000 / 0xf000 / 0x20000。旧 NVS 不在擦写范围。正常升级改 OTA。
4. USB console 首次维护：先 spark_ip 192.168.2.x，或用 tools/provision.py --port <端口> --url http://192.168.2.x:8787/stat --ssids <名称> --name <设备名> --rotation ccwr（密码在隐藏提示自行输入，不放聊天/Git）；设备 IP 用 wifi show 验证；status 看新版本、fan、真实 Wi-Fi 数据。ESP32 不依赖主机名；目标 URL 只能是私网 IPv4 http://IP:8787/stat，USB 不接受控制采样。
5. TLS 管理初始化：python3 tools/tower_remote.py provision --port /dev/cu.usbmodemXXXX --out "$HOME/.config/dgxtower/device-01" --reboot 。私钥在 USB 侧专门生成，证书/令牌均不入库。ESP32 DHCP 保留地址，浏览器以可信证书访问其 HTTPS IP，或者用客户端 status --creds <目录>。禁止 skip-cert、HTTP 明文配密。局域网数据是固定 IP 的 HTTP 只读服务，不是密码认证的安全控制网络，勿暴露公网。
6. HTTPS 页面配置温控曲线、Spark IP、Wi-Fi、显示名称/旋转；网络批次 NVS 单记录暂存，重启后需验证真实 Wi-Fi feed 且 ESP32 自身 IP 仍匹配证书，否则 180 秒后回退。若换网导致 ESP IP 改变，需要 USB 恢复/重新配证。
7. OTA 只上传 sparkesp32.bin，从可信 SHA256SUMS 核验，双槽先建立有效基线、写另一槽、应用项目标识 dgxtower_c6_147 和版本后缀 -tower 校验，更新过程中发送100%命令。重启候选需验证3个不同时间戳真实 Wi-Fi 样本且控制/TLS/固定IP健康，失败回退。未做实际芯片OTA前不视为已验证。

## 软件策略
- CPU/GPU/内存、主机最大温度、功耗、RUN/QUE 延续 v3；读本机 GPU 与 SoC/CPU 最大值，无中央 SparkDash 依赖。
- 温控默认 60/80/3/30/100/5（目标、全速、迟滞°C、最低及常规最高%、启动秒数），同一 PWM 信号控制两只风扇；25 kHz 标称固定。高温达到全速阈值强制100%，即使配置常规上限60%，也不压制保护。
- 背部 LED 永久熄灭。正常沿用界面；75–80°C 或 QUE>5 橙警，>80°C、GPU stuck、温度无效、已在线后掉线、控制错误红警；新严重告警红色半透明三次，然后红色框/告警栏1Hz闪烁，数值留可读。无真实数据全速。
- 双向前面板 V5、通用插板和2mm定位垫，字段显示 USB 口可向下，先验证圆角像素开窗、卡扣、插板和线缆。机架后部支架未改。

## 台架首次验收
- 正确型号/Flash/NVS 身份保留；先一块备用板、外置 12V 风扇及 USB 维护；5V 和12V 上电稳定，地线一致。
- GPIO18 与风扇 pin4 实测 25kHz；逻辑电平对、命令30/50/100对应波形和两扇转动；断开 PWM 或 ESP32 重启，风扇应全速。检查 LCD 背光独立无异常。
- 手机或Mac 浏览器证书受信，错误令牌401、未授权 OTA/配置拒绝，Wi-Fi/密码不回显，修改参数重启保存；显示屏抬头显示唯一对应的 Spark，调其他Spark温度不影响本机。断网及坏URL立即或5s数据到期全速，重新连网正常。
- 预警、严重闪烁、失联、正常恢复的实屏截图；给屏幕全白/全彩图确认无遮挡黑边；风扇降速命令不代表实际 RPM，如需转速闭环再接tach。
- 实板验证合法 OTA/错误哈希/错板型拒绝、受控断网和候选未确认回滚，以及重新启动保留名称、Wi-Fi、温控；不在现役生产机故意做故障注入。
