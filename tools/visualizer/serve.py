#!/usr/bin/env python3
"""
启动本地网页可视化（ESP32 IMU）

用法:
    python3 tools/visualizer/serve.py

浏览器会打开 http://127.0.0.1:8765 ，点「连接串口」选择 /dev/ttyACM0 即可。

注意:
  - Web Serial 只支持 Chrome / Edge
  - 串口同一时刻只能被一个程序占用，先用 Ctrl+] 退出 idf.py monitor / Teleplot
"""

import http.server
import os
import shutil
import socketserver
import subprocess
import sys
import threading
import webbrowser

PORT = 8765
ROOT = os.path.dirname(os.path.abspath(__file__))
URL = f"http://127.0.0.1:{PORT}/index.html"


class Handler(http.server.SimpleHTTPRequestHandler):
    def __init__(self, *args, **kwargs):
        super().__init__(*args, directory=ROOT, **kwargs)

    def log_message(self, fmt, *args):   # 安静一点
        pass


def open_browser():
    # 优先用 Chrome（Web Serial 支持最好）
    for name in ("google-chrome", "chromium", "chromium-browser"):
        path = shutil.which(name)
        if path:
            subprocess.Popen([path, f"--app={URL}"],
                             stdout=subprocess.DEVNULL,
                             stderr=subprocess.DEVNULL)
            return
    webbrowser.open(URL)


def main():
    socketserver.TCPServer.allow_reuse_address = True
    try:
        httpd = socketserver.TCPServer(("127.0.0.1", PORT), Handler)
    except OSError as e:
        print(f"端口 {PORT} 被占用: {e}")
        sys.exit(1)

    print(f"可视化页面: {URL}")
    print("按 Ctrl+C 退出")
    print()
    print("浏览器里点「连接串口」，选择 /dev/ttyACM0")
    print("如果提示端口被占用，先关掉 idf.py monitor 或 Teleplot")

    threading.Timer(0.8, open_browser).start()
    try:
        httpd.serve_forever()
    except KeyboardInterrupt:
        print("\n已退出")
    finally:
        httpd.server_close()


if __name__ == "__main__":
    main()
