# MSU2 離線檢查

從專案根目錄使用 Python 3.9+ 標準庫。所有範例均不開啟裝置，不提供燒錄功能。

## 合成 ChipID

```sh
python3 scripts/offline/chipid.py 0x035A06F1
python3 -B -m unittest discover -s scripts/offline -v
```

依 [WCH SDK 的 DBGMCU_GetCHIPID 表](https://github.com/openwch/ch32x035/blob/af1c85f9dada11d71ceaa8866b8874399567e97e/EVT/EXAM/SRC/Peripheral/src/ch32x035_dbgmcu.c#L96-L114)，只忽略位元 7..4。輸入須為八位十六進位數字，可加 0x。格式錯誤或表外值回傳退出碼 2。
例值符合 CH32X033F8P，03570601 符合 CH32X035F7P。匹配不能確認完整訂購尾碼、板上型號或正在執行的韌體。請勿代入 USB VID/PID、UID 或 ISP ID，工具無法驗證數值來源。

## Intel HEX 主區檢查

```sh
python3 scripts/offline/check_hex.py physical.hex
python3 scripts/offline/check_hex.py --assume-zero-alias zero-based.hex
```

請換成本機可信的一般檔案，勿提供連結或裝置路徑。依 [Intel HEX 格式](https://www.keil.com/support/docs/1584/_hlp_hexfile.htm)與 [WCH 記憶體圖](https://ch32-riscv-ug.github.io/CH32X035/datasheet_en/CH32X035RM.PDF#page=5)採保守子集。

- 預設只接受從 0x08000000 起連續排列的主區資料，終點不含 0x0800F800（62 KiB）。不接受 BOOT、選項或廠商資料。零基址須明示假設，僅檢查 [0, 0xF800)，不轉址也不確認 BOOT 映射。
- 限 2 MiB 以內文字，僅接受 00 資料、04 線性高位址與結尾唯一的 01 EOF。拒絕長度或校驗和不符、未知類型、空資料、缺口、重疊、亂序、跨 64 KiB 回繞、基址不符與主區越界。合法但不在子集的 HEX 也會被拒絕。
- 成功輸出 JSON，含原檔與解碼資料各自的 SHA-256、長度及半開位址區間。拒絕時退出碼 2。即使格式通過，仍可能缺少尾段或內容遭替換，須另有可信長度與摘要才能比對。結果不能確認版本、板型相容、可啟動或可復原。未推算實際擦寫或驗證範圍。

## 外部素材 Flash 的擦除對照

```sh
BUILD_DIR="$PWD/results/local-flash-tests" bash msu2_macos_app/scripts/test.sh
```

[假傳輸測試](../../msu2_macos_app/tests/test_flash.cpp)沿用[主機的 256 B 邏輯頁](../../msu2_macos_app/docs/FLASH_PROTOCOL.txt)，每張圖 100 頁。依 [PUYA P25Q80SU V1.5](https://www.puyasemi.com/download_path/数据手册/Flash%20芯片/P25Q80SU_Datasheet_V1.5.pdf#page=33)設定五種假設，分別向外對齊 256 B、512 B、4 KiB、32 KiB 或 64 KiB 擦除，假設韌體不回填鄰頁。這些都與 MCU 主區分開。

每案經主機寫入並讀回 25,600 B，再獨立比對整份 1 MiB 模擬記憶體。從第 3826 頁開始，前兩種不影響鄰頁，4 KiB 會多擦前 2 頁與後 10 頁。改從奇數頁 3827 開始，512 B 也會多擦前後各一頁。測試通過表示能觀察到預期的保留或損失。實際晶片、設定、韌體擦除策略及斷電持久性均待實機確認。
