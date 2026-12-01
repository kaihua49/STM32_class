"""
macropad_host.py  —  Lab09 MacroPad 電腦端
STM32 透過 ST-LINK 虛擬 COM port 送 "BTN n"，這支程式收到後查 ACTIONS 執行，
並回覆：ACK n  →（執行）→  OK n / ERR n

安裝： pip install pyserial
執行： python macropad_host.py          (自動找 ST-LINK 的 COM port)
       python macropad_host.py COM5     (手動指定)
加新功能只改 ACTIONS，STM32 不用重燒。
"""
import os
import sys
import subprocess
import webbrowser

import serial
import serial.tools.list_ports

BAUD = 115200

# ===== 按鍵對照表（就是你 Excel 那張）=====
ACTIONS = {
    1: {"name": "Claude",  "type": "open", "value": "https://claude.ai"},
    2: {"name": "Discord", "type": "run",  "value": r"%LOCALAPPDATA%\Discord\Discord.exe"},
    3: {"name": "YouTube", "type": "open", "value": "https://youtube.com"},
    4: {"name": "記事本",   "type": "run",  "value": "notepad.exe"},
}


def do_action(n):
    """執行第 n 顆鍵的動作，成功回 True，失敗丟出例外。"""
    act = ACTIONS[n]                       # 表裡沒有 → KeyError
    if act["type"] == "open":
        webbrowser.open(act["value"])
    elif act["type"] == "run":
        path = os.path.expandvars(act["value"])   # 展開 %LOCALAPPDATA%
        subprocess.Popen([path])
    else:
        raise ValueError(f"未知的 type: {act['type']}")
    return True


def find_port():
    """找 ST-LINK 的虛擬 COM port。"""
    for p in serial.tools.list_ports.comports():
        desc = f"{p.description} {p.manufacturer}".upper()
        if "STLINK" in desc or "ST-LINK" in desc or "STMICRO" in desc:
            return p.device
    return None


def main():
    port = sys.argv[1] if len(sys.argv) > 1 else find_port()
    if not port:
        print("找不到 ST-LINK COM port，請手動指定，例如：python macropad_host.py COM5")
        for p in serial.tools.list_ports.comports():
            print("  ", p.device, "-", p.description)
        return

    with serial.Serial(port, BAUD, timeout=1) as ser:
        print(f"已連線 {port}，等待按鍵…（Ctrl+C 結束）")
        while True:
            line = ser.readline().decode(errors="ignore").strip()   # 1. 收一行
            if not line:
                continue
            print("收到:", line)

            parts = line.split()                                      # 2. 拆指令
            if len(parts) != 2 or parts[0] != "BTN" or not parts[1].isdigit():
                ser.write(b"ERR 0\n")
                continue
            n = int(parts[1])

            ser.write(f"ACK {n}\n".encode())                          # 先回 ACK
            try:
                do_action(n)                                          # 3+4. 查表執行
                ser.write(f"OK {n}\n".encode())
                print(f"  → {ACTIONS[n]['name']} OK")
            except Exception as e:
                ser.write(f"ERR {n}\n".encode())
                print(f"  → ERR: {e}")


if __name__ == "__main__":
    try:
        main()
    except KeyboardInterrupt:
        print("\n結束")
