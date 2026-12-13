# MSU2 離線檢查

從專案根目錄使用 Python 3.9+ 標準庫。所有範例均不開啟裝置，不提供燒錄功能。

## 合成 ChipID

```sh
python3 scripts/offline/chipid.py 0x035A06F1
python3 -B -m unittest discover -s scripts/offline -v
```

依 [WCH SDK 的 DBGMCU_GetCHIPID 表](https://github.com/openwch/ch32x035/blob/af1c85f9dada11d71ceaa8866b8874399567e97e/EVT/EXAM/SRC/Peripheral/src/ch32x035_dbgmcu.c#L96-L114)，只忽略位元 7..4。輸入須為八位十六進位數字，可加 0x。格式錯誤或表外值回傳退出碼 2。
例值符合 CH32X033F8P，03570601 符合 CH32X035F7P。匹配不能確認完整訂購尾碼、板上型號或正在執行的韌體。請勿代入 USB VID/PID、UID 或 ISP ID，工具無法驗證數值來源。
