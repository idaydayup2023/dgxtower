# display-agent（独立 Spark 服务）

每台 Spark 只安装自己的 service，ESP32 在固件中填写该 Spark 的固定私网 IPv4。仅运行 HTTP /stat?v=3 与 /healthz，本地读取 /proc、thermal zones、nvidia-smi 和 localhost 推理指标；无中央 SparkDash 服务依赖、没有 USB 串口探测，Python 3 标准库即可。

```bash
cd display-agent
sudo ./install.sh --spark-ip 192.168.2.9 --display-ip 192.168.2.101
systemctl is-active dgxtower-display
curl -fsS 'http://192.168.2.9:8787/stat?v=3'
```
地址是示例，改成每台 Spark 和 ESP32 实际 DHCP 保留地址。systemd IPAddressAllow 只允许本机及配对 ESP32 IP，脚本若检测到已启用 UFW，则仅为该配对 IP 添加 TCP 8787 精确规则；不要对外网开放。原 SparkESP32 正在占用端口时安装器停止，不自行关停旧服务。运行参数在 /etc/dgxtower-display/inference.env，默认本机 TensorFold/vLLM 127.0.0.1:8888/metrics，token 未配置用既有 dummy；不要把任何密钥提交。旧 legacy_usb_install.sh 是历史参考，当前安装只用 install.sh。 
