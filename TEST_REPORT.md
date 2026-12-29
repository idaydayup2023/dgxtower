# DGX Tower 1.5.1-tower 软件交付验证

本地开发分支：local/dgxtower-display-fan。目标：微雪 ESP32-C6-LCD-1.47，实测 8MB Flash；默认每台 Spark 配一块屏、两个 80mm 四线 12V 风扇。

## 构建和完整性

- ESP-IDF 5.5.6，目标 esp32c6；实际完整编译 nativeusb 及 default 两种变体成功。
- 两套应用镜像分别为 1,702,656 / 1,725,952 字节，OTA 单槽 0x3F0000，约 58% 余量。
- 两套 sdkconfig 均核实 8MB Flash、bootloader 回滚开关开启；nativeusb 为 USB Serial/JTAG 控制台，default 为 UART 控制台。
- 两套 split 包各含 bootloader、partition-table、ota_data_initial、sparkesp32.bin、flash_args、IMAGE_INFO；全部通过 SHA256SUMS。
- 原 NVS 0x9000/0x6000；OTA 数据 0xf000，双槽 0x20000/0x410000；首次迁移必须读取实际 Flash ID 和旧分区表、完整备份，再执行 flash_tower.py。官方商品页标称 4MB，禁止将本版写入实测非8MB板。
- nativeusb 应用 SHA256: bde21f1553d2f3e0b9b435f3a0cf508bbc8863ce77ac483507aeefa923cfee4e
- default 应用 SHA256: fb5a4cd2120b982473651aa3bb7d45e4c3deff63a8047b9173781df08cf4acf7

包路径：display-firmware/dist/sparkesp32-waveshare-esp32c6-lcd-1.47-firmware-1.5.1-tower-{nativeusb,default}/。

## 主机回归

86 个 Spark agent 单元测试、27 个板卡测试、126 个协议解析检查、92 个状态机检查，以及新增告警/风扇/远程策略检查。
额外检查：浏览器脚本模拟 DOM、HTTPS 证书钉扎/错误令牌、SHA 上传校验；C 主机 ASan/UBSan；Python ruff；安装与构建脚本语法。
真实 LCD 截图、风扇 PWM、电源、NVS 写入、无线升级/回滚及 Spark Linux systemd 安装联调属于下一阶段实物验收，不能以主机测试替代。shellcheck 工具未安装，使用 bash -n 作语法检查。

机械 V5 三款面板和共用插板均已进行闭合网格及数字装配检查；未打印试装，孔位、实际模块厚度、公差、承重、USB 线和后部净空需实物验证。后安装支架暂不调整。

## 交付边界

没有刷写任何现役 ESP32，没有在任何 Spark 部署或更改服务，没有推送 Git。原 fan-ctl / spark-status 工程不变。请依据 DGX_TOWER_DEPLOYMENT.md 的首次维护和台架验收顺序，先在备用板完整通过，再用于生产设备。
