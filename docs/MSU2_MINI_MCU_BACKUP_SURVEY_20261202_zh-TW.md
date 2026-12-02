# MSU2 Mini MCU 韌體備份可行性

2026-12-02，MCU-SURVEY-02。**目前可確認的是原廠文件所述的 Mini 設計。手上裝置的 PCB 版次、MCU、現行韌體版本、讀保護與可還原性均未確認。** 尚無與實板配對的原廠恢復映像。現階段可先做板型與來源核對，讀回與還原各需另外驗證。本輪只查公開文件與工具原始碼。第三方 HEX／BIN 的既有雜湊及格式重算見 [MCU 讀回研究](MSU2_MINI_MCU_READBACK_20261202_zh-TW.md)。

## 證據與信心

「高」表示原始文件、程式碼或公開索引直接支持該項敘述。「中」表示有第一手依據，套到目標板仍欠核對。「未知」表示目前缺少可用於判定手上裝置的證據。

| 項目 | 信心與結論 |
| --- | --- |
| 原廠的 Mini 設計 | **高（文件）／未知（實板）。** 墨砺 v1.10 系列指南 §1–3 涵蓋 0.96 吋 MSU2_MINI，列出主控 `CH32X033F8P6` 與外部素材 Flash `P25D80`。本輪取得原廠 PDF，Git blob `4f80b265500af3af9f8210761101535bba8b6ef3` 與原廠檔案樹相符。第三方作者對其 `MSU2M-24Q3` 的紀錄也列出同一 MCU。仍需由手上板的絲印或可追溯的製造紀錄建立對應。 [墨砺系列指南原件](https://gitee.com/mo-li-gong/msu2-series-usb-screen/raw/master/说明文档/使用及开发指南-MSU2系列可编程USB屏幕_20241102224357.pdf#page=3) · [第三方板型紀錄（固定版）](https://raw.githubusercontent.com/hsushjk/Open_MSU2_MINI/74d3c6309fe6b454471d49c04b0ff4deec7abdca/README.md) |
| 原廠 MCU 映像 | **高（索引範圍）／未知（相符檔）。** 本輪 Gitee `master` 遞迴查詢回傳七個節點及 `truncated: false`，無 MCU 映像。發行 API 回傳空陣列。指南有更新流程，仍缺可配對實板的檔案、版本及雜湊。其他通路及供應商私下提供的檔案尚待核對。 [原廠檔案樹](https://gitee.com/api/v5/repos/mo-li-gong/msu2-series-usb-screen/git/trees/master?recursive=1) · [原廠發行 API](https://gitee.com/api/v5/repos/mo-li-gong/msu2-series-usb-screen/releases) |
| LITE／Reset 線索 | **高（LITE 分類）／未知（Reset 目標）。** 墨砺作者頁將 1.47 吋 LITE 的 MCU HEX 與外部素材 BIN 分開。該頁的索引快照另列 `MSU2_Reset_Firmware_V1.0.hex`，本輪取得的頁面正文未交代其用途或支援板型。這些線索無法支持用於 Mini 還原。 [墨砺作者的 LITE 頁](https://oshwhub.com/einx/msu2_lite_pcb) |
| 第三方 1.0.9 | **高（發行及協定）／未知（本板能否運行）。** 發行標籤指向 `e33fed2dcfe07445c97aaa6c80cd4c1fb2f4e361`。作者針對 `MSU2M-24Q3` 的獨立實作採用 `FE0D`、`OPMSU`／`OKMSU`，目前 App 的自動選擇條件及顯示協定則為 `FE0C`、`MSN`／`MSNCN`。第三方 FE0D 映像不可當原廠備份。USB PID 與握手只能作為運行環境比對項目，無法單獨辨認 MCU、程式版本或讀保護。 [1.0.9 發行](https://github.com/hsushjk/Open_MSU2_MINI_FW/releases/tag/1.0.9) · [作者的協定（固定版）](https://raw.githubusercontent.com/hsushjk/Open_MSU2_MINI/74d3c6309fe6b454471d49c04b0ff4deec7abdca/PROTOCOL.md) · [App 選擇條件](../msu2_macos_app/src/app.mm#L381) · [顯示協定](../msu2_linux_v0_3/docs/PROTOCOL.txt) |
| 讀保護與解除風險 | **高（X035 手冊）／中（X033 適用推論）／未知（實板狀態）。** WCH 的 X035/X033 共同資料手冊列出 X033F8P6，但 X035 參考手冊 §20.5.4 的解除讀保護後自動擦除說明未逐型號點名 X033。須取得 WCH 對實際型號及版本的適用確認。解除保護不得列入保留原始程式的讀回路徑。 [WCH 官方產品資料](https://www.wch-ic.com/products/CH32X035.html) · [WCH 共同資料手冊（鏡像）](https://ch32-riscv-ug.github.io/CH32X035/datasheet_en/CH32X035DS0.PDF#page=2) · [WCH X035 參考手冊 §20.5.4（鏡像）](https://ch32-riscv-ug.github.io/CH32X035/datasheet_en/CH32X035RM.PDF#page=249) |

## 候選讀回路徑

- **不接探針的識別。** 既有照片、板號、MCU 印字及供應商針對該板的出貨紀錄可先建立身分。既有 USB 與握手紀錄可當日後功能基準。這一步無法判定目前讀保護。
- **WCH-Link／`wlink`，有條件的候選。** 固定版列有 `CH32X033F8P6`。原始碼的 `status` 會 attach、讀取除錯資訊，可能暫停 MCU。工具只在支援條件下查讀保護，且布林值以受保護旗標判定。只有 `false` 或沒有報錯時，保護狀態仍可為未知。`dump` 會將長度向上取整到 4 bytes，遇已知異常序列可能只發警告並繼續輸出，CLI 日誌有可能列要求長度而非輸出長度。應直接核對檔案長度及工具紀錄。程式碼性質有高信心，特定板、探針與探針韌體的組合仍未驗。 [晶片表](https://github.com/ch32-rs/wlink/blob/c77c4a92111e5a0ba5b1742707d36935896ac636/src/chips.rs#L57-L65) · [查詢實作](https://github.com/ch32-rs/wlink/blob/c77c4a92111e5a0ba5b1742707d36935896ac636/src/operations.rs#L118-L154) · [讀取實作](https://github.com/ch32-rs/wlink/blob/c77c4a92111e5a0ba5b1742707d36935896ac636/src/operations.rs#L324-L348) · [CLI 長度紀錄](https://github.com/ch32-rs/wlink/blob/c77c4a92111e5a0ba5b1742707d36935896ac636/src/main.rs#L281-L294)
- **USB ISP／WCHISPTool。** 指南 §2 說明的是更新，包含解除保護及下載。WCH 的公開工具說明也以寫入與驗證為主。本輪未找到明確支持此板 USB ISP 匯出現有 MCU 程式、且全程不修改非揮發資料的第一手證據。固定版 `wlink` 寫入與擦除路徑亦可能先解除保護。App 和 Android 工具的素材 Flash 功能只涉及外部存儲。 [WCHISPTool 官方說明](https://www.wch-ic.com/downloads/WCHISPTool_Setup_exe.html) · [wlink 寫入／擦除實作](https://github.com/ch32-rs/wlink/blob/c77c4a92111e5a0ba5b1742707d36935896ac636/src/operations.rs#L223-L258) · [App 素材 Flash 協定](../msu2_macos_app/docs/FLASH_PROTOCOL.txt) · [Android 工具作者文件](https://github.com/Carteahere/MSU2-USB-Screen-Android#协议说明)

## 後續驗證順序與停止條件

1. **先核對身分與來源。** 從既有資料整理 PCB 版號、晶片印字與可追溯的出廠／韌體版本，並向墨砺核對相符板型、版本、來源、SHA-256、涵蓋區段、目標協定及官方復原程序。同時確認 Reset 附件的用途。若線索互相矛盾或身分仍不明，停止為本板選映像或探針接法。原廠未能提供相符映像時，原廠還原路徑仍待確認。
2. **先在相容備用板驗證查詢。** 若另行授權實機，從該版原理圖及晶片文件核定除錯介面、供電與接法、工具和探針韌體版本、允許的非揮發區段以及保護狀態判讀。由指定測試者確認單一目標，先用已知狀態備用板核對查詢結果及 attach 後可回到正常工作。只接受與文件和已知基準相符的明確未保護判讀。任一項無法確認、有保護、出現拒讀／警告、要求解鎖或裝置無法回到正常狀態，停止。查詢計畫排除解除保護、擦除、寫入、改 option bytes 及自動更新。
3. **保護明確且範圍獲准後才讀取。** 對每個核定區段做兩次獨立讀取，記錄板型與版本、工具版本、起點及預期／實際長度、原始日誌、退出碼、SHA-256 及逐 byte 比對。分開列明 MCU 程式區、system／boot、option bytes 的涵蓋與缺口，外部素材另列。位址或長度不符、兩份不同、全零或全 `FF` 而無合理依據、警告或非預期重啟都停止。原始映像與裝置資訊保存在受限的本機證據目錄。兩次一致僅能確認指定區段的重複讀取結果。
4. **另行驗證還原。** 還原前需有可追溯的映像或穩定讀回，核定地址映射、各區段的覆寫政策、板型與面板相容性，並確認啟動區、option bytes、校正或裝置特有資料是否需要保留。任何必要區段缺失、來源不明、板型不符或副作用未知時停止。另行授權後，先且只在相容備用板驗證寫入範圍、讀回比對、冷啟動、原有 USB 識別、`MSN`／`MSNCN`、顯示與素材行為；任一項失敗都不對原板試寫。
