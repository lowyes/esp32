#!/usr/bin/env bash
#
# 交互式写入 WiFi 账号密码到 sdkconfig
#
# 为什么不用直接改源码: sdkconfig 已被 .gitignore 排除, 凭据不会进 git;
# 而源码里的 CONFIG_WIFI_SSID / CONFIG_WIFI_PASSWORD 只是编译时读这两个值。
#
# 用法: ./set_wifi.sh
set -euo pipefail
cd "$(dirname "$0")"

echo "ESP32-S3 只支持 2.4GHz 频段, 5GHz 的 SSID 连不上。"
read -r -p "WiFi 名称 (SSID): " SSID
read -r -s -p "WiFi 密码 (输入不显示): " PASS
echo

python3 - "$SSID" "$PASS" <<'PY'
import os, sys

ssid, pwd = sys.argv[1], sys.argv[2]

def esc(v):
    return v.replace('\\', '\\\\').replace('"', '\\"')

def set_key(lines, key, value):
    new = f'{key}="{esc(value)}"'
    out, done = [], False
    for line in lines:
        if line.startswith(key + '='):
            out.append(new)
            done = True
        else:
            out.append(line)
    if not done:
        out.append(new)
    return out

path = 'sdkconfig'
lines = []
if os.path.exists(path):
    with open(path, encoding='utf-8') as f:
        lines = f.read().splitlines()

lines = set_key(lines, 'CONFIG_WIFI_SSID', ssid)
lines = set_key(lines, 'CONFIG_WIFI_PASSWORD', pwd)

with open(path, 'w', encoding='utf-8') as f:
    f.write('\n'.join(lines) + '\n')

print(f'已写入 sdkconfig: SSID="{ssid}", 密码长度={len(pwd)}')
PY

echo
echo "下一步: 重新编译 + 烧录"
echo "  idf.py build"
echo "  idf.py -p /dev/ttyACM0 flash monitor"
