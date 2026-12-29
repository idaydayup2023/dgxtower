# 最新机械候选：V5 精确像素开窗 + 通用后插板

打印选其一：
- FrontCassette_Offset9mm_Reversible_ESP32_v5_BackInsert.stl
- BehindFan_Offset9mm_Reversible_ESP32_v5_BackInsert.stl
- LinearSlots_Offset9mm_Reversible_ESP32_v5_BackInsert.stl

每面板另打印：
- ESP32_Reversible_BackInsert_v5.stl（一个，滑入四个对称导轨，不需另插销）
- ESP32_Reversible_Positioning_Shim_2mm.stl（一个，放在无 USB-C 的板端，翻转模块时换边）

先打印 ESP32_ExactAA_Window_Test_Gauge_v4.stl 小样，对准实际屏幕验证黑边和像素：开孔 17.3892×32.352 mm、R2.30，严格按原厂标称的有效区，无额外公差。V3 Rounded 留了单边0.3mm，V4 ExactAA 为无插板的精确像素窗，V5 在 V4 上增加导轨/插板。

插板底部离原厂模块厚度上限约0.3mm，实际可在原卡扣背部适当填非导电薄软垫降低晃动；不压SD/USB、芯片或玻璃。插板从外部装配时沿竖向滑入，卡扣凸点锁定；上下USB通道相同，翻转整个面板后板卡仍可统一 USB-C 朝下。正式生产前必须检验实际插头、按钮凸出、插板滑入、软垫与机架后部净宽。机架后安装支架未改动。

所有 V5 成件单一封闭网格，最终锁定位置没有 CAD 实体交叠。未进行实物打印、受载和疲劳试验。原始 stls 及早期候选均保留，*_Offset9_base.stl 是中间模型没有屏幕孔，不能用于本版打印。
