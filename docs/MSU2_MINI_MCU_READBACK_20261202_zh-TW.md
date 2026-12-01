# MSU2 Mini MCU 韌體來源與讀回研究

2026-12-02 離線研究。**手上裝置的實際 PCB／MCU 型號、讀保護狀態與是否可還原均未知。相符的原廠 MCU 映像尚未確認，也尚無實機讀回或還原證據。**

## 韌體來源

- 原廠墨砺的公開 `master` 遞迴檔案樹回傳 7 個節點，`truncated: false`，其中系列指南的 blob SHA 為 `4f80b265500af3af9f8210761101535bba8b6ef3`。該樹未列出 `.hex`、`.bin`、`.elf` 或 `.dfu`。系列指南分別說明 MCU 更新與 P25D80 外部素材 Flash。要確認原廠映像，仍需依實際 PCB 與韌體版本向供應商核對原始映像、相容範圍及恢復方式。 [墨砺公開庫](https://gitee.com/mo-li-gong/msu2-series-usb-screen) · [遞迴檔案樹](https://gitee.com/api/v5/repos/mo-li-gong/msu2-series-usb-screen/git/trees/master?recursive=1) · [系列指南 PDF](https://gitee.com/mo-li-gong/msu2-series-usb-screen/raw/master/说明文档/使用及开发指南-MSU2系列可编程USB屏幕_20241102224357.pdf)
- 第三方 `Open_MSU2_MINI_FW` 1.0.9 是作者針對 `MSU2M-24Q3`／`CH32X033F8P6` 的獨立實作，採用 USB PID `FE0D` 與 `OPMSU`／`OKMSU`。現有 App 的自動選擇條件使用 `FE0C`，顯示協定採用 `MSN` 廣播及 `MSNCN` 握手。**第三方 FE0D 映像不可當原廠備份。** [第三方 1.0.9 發行](https://github.com/hsushjk/Open_MSU2_MINI_FW/releases/tag/1.0.9) · [作者的板型資料](https://raw.githubusercontent.com/hsushjk/Open_MSU2_MINI/74d3c6309fe6b454471d49c04b0ff4deec7abdca/README.md) · [作者的 1.0.9 協定](https://raw.githubusercontent.com/hsushjk/Open_MSU2_MINI/74d3c6309fe6b454471d49c04b0ff4deec7abdca/PROTOCOL.md) · [App 選擇條件](../msu2_macos_app/src/app.mm) · [現有顯示協定](../msu2_linux_v0_3/docs/PROTOCOL.txt)

## 第三方 1.0.9 的 HEX／BIN 格式

以發行頁的兩個資產為準，標籤指向提交 `e33fed2dcfe07445c97aaa6c80cd4c1fb2f4e361`。 [1.0.9 發行資產](https://github.com/hsushjk/Open_MSU2_MINI_FW/releases/tag/1.0.9) · [來源提交](https://github.com/hsushjk/Open_MSU2_MINI_FW/commit/e33fed2dcfe07445c97aaa6c80cd4c1fb2f4e361)

| 檔名 | 大小（bytes） | SHA-256 |
| --- | ---: | --- |
| `msu2_proto_fw.hex` | 57,294 | `27b632aaeff20525aa79534102a06f992dd4e573bf2e020619b389fef663d448` |
| `msu2_proto_fw.bin` | 20,366 | `f7aef9e59f306b6d7dd4a2ade72273c285663363cd7c992b4b2c4b775a1e4e67` |

HEX 有 1,273 筆 `00` 資料紀錄和一筆 `01` EOF，所有紀錄的長度及 checksum 均通過。資料覆蓋 HEX 紀錄位址 `0x0000–0x4F8D`，無重疊或缺口，共 20,366 bytes，與 BIN 逐 byte 相同。該位址範圍只描述檔案內容，實際燒錄位置、相容性及可還原範圍仍待確認。 [Intel HEX 格式（Arm Keil 工具文件）](https://www.keil.com/support/docs/1584/_hlp_hexfile.htm)

將兩個發行資產置於 Git 工作樹外，在該目錄使用標準 Python 3 重算。本段只接受此發行資產使用的 `00`／`01` 紀錄。

```sh
python3 - <<'PY'
from hashlib import sha256
from pathlib import Path

hex_file = Path("msu2_proto_fw.hex").read_bytes()
bin_file = Path("msu2_proto_fw.bin").read_bytes()
for name, data in (("HEX", hex_file), ("BIN", bin_file)):
    print(name, len(data), sha256(data).hexdigest())

memory = {}
records = 0
eof = False
for number, line in enumerate(hex_file.decode("ascii").splitlines(), 1):
    if eof or not line.startswith(":"):
        raise ValueError(f"Invalid record at line {number}")
    record = bytes.fromhex(line[1:])
    if len(record) < 5 or len(record) != record[0] + 5 or sum(record) % 256:
        raise ValueError(f"Invalid length or checksum at line {number}")
    address = int.from_bytes(record[1:3], "big")
    if record[3] == 1 and address == 0 and record[0] == 0:
        eof = True
        continue
    if record[3] != 0:
        raise ValueError(f"Unexpected record type at line {number}")
    records += 1
    for offset, byte in enumerate(record[4:-1], address):
        if offset in memory:
            raise ValueError(f"Overlapping address {offset:#06x}")
        memory[offset] = byte

addresses = sorted(memory)
if not eof or not addresses:
    raise ValueError("Missing EOF or data")
first, last = addresses[0], addresses[-1]
if len(addresses) != last - first + 1 or bytes(memory[a] for a in addresses) != bin_file:
    raise ValueError("HEX has gaps or differs from BIN")
print(f"{records} data records, 1 EOF, {first:#06x}–{last:#06x}, {len(addresses)} bytes")
PY
```

## 讀回證據與檢查點

- `wlink` 固定於 `c77c4a92111e5a0ba5b1742707d36935896ac636`。晶片 ID 表列出 `CH32X033F8P6`。原始碼顯示 `status` 涉及 attach，資訊查詢可能暫停 MCU，且僅在符合條件時查讀保護。保護值的布林轉換只比對受保護旗標，單一 `false` 不足以排除未知回傳。`dump` 讀取指定記憶體，長度向上取整至 4 bytes 的倍數，並可能在警告後仍輸出資料。這些是固定版的程式行為，特定主板、探針與探針韌體組合仍待驗證。 [晶片表](https://github.com/ch32-rs/wlink/blob/c77c4a92111e5a0ba5b1742707d36935896ac636/src/chips.rs#L57-L65) · [CLI](https://github.com/ch32-rs/wlink/blob/c77c4a92111e5a0ba5b1742707d36935896ac636/src/main.rs) · [探針操作](https://github.com/ch32-rs/wlink/blob/c77c4a92111e5a0ba5b1742707d36935896ac636/src/operations.rs)
- 如另行授權實機評估，先依實板和型號專屬資料核對 PCB、晶片、記憶體配置及探針接法，再核對工具版本與唯一目標。遇保護狀態未知、識別不符、拒讀、工具警告或解鎖提示即停止。WCH 的 CH32X035 參考手冊 §20.5.4 記載解除讀保護會自動擦除主程式區，可作風險依據，實際晶片行為仍須依其文件核對。保留原始程式的讀回計畫以查詢及讀取為限，排除解鎖、擦除及寫入。 [WCH 參考手冊下載頁](https://www.wch-ic.com/downloads/CH32X035RM_PDF.html) · [WCH 手冊 §20.5.4（文件鏡像）](https://ch32-riscv-ug.github.io/CH32X035/datasheet_en/CH32X035RM.PDF#page=249)
- 若確認未受保護且獲准讀取，對經核定的相同區段獨立讀回兩次，核對位址、預期及實際長度、工具紀錄、SHA-256 與逐 byte 內容。分別確認已涵蓋的 MCU 程式區、system／boot 區與 option bytes。P25D80 外部素材 Flash 另計。兩次一致只證明指定範圍的讀回一致。可還原性仍須另行在相容備用板驗證。 [外部素材 Flash 協定](../msu2_macos_app/docs/FLASH_PROTOCOL.txt)
