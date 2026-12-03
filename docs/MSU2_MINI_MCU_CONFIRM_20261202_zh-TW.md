# MSU2 Mini 實板與韌體身分查核

2026-12-02，MCU-CONFIRM-03。在 [MCU 備份可行性調查](MSU2_MINI_MCU_BACKUP_SURVEY_20261202_zh-TW.md) 基礎上，比對現行專案與舊 checkout 可得的既有影像、歷史 USB／握手紀錄、墨砺原廠指南和原廠公開來源。2026-10 的紀錄保留 USB 枚舉及 `MSN01`／`MSNCN` 握手。12/2 23:41–23:42（台北）QA3n 的被動枚舉在當時的 Mac 上觀察到唯一 `FE0C` 候選，該次只記錄 USB 描述。**手上實板的 MCU 精確料號／PCB 版次、讀保護、現行韌體 build、相符原廠還原映像仍未確認。**

| 問題 | 直接證據 | 對手上實板的判定 |
| --- | --- | --- |
| MCU 料號與 PCB 版次 | 墨砺 v1.10 指南 §1–2 列出 0.96 吋 Mini 設計採用 `CH32X033F8P6`。Mini 硬體頁的 PCB 底部仿真圖標示 `MN:MSU2M-24Q3`，同頁原理圖 U1 標示 `CH32X033F8P6`，建立原廠文件中的板型與 MCU 對應。[墨砺指南](https://gitee.com/mo-li-gong/msu2-series-usb-screen/raw/master/说明文档/使用及开发指南-MSU2系列可编程USB屏幕_20241102224357.pdf#page=3) · [Mini 硬體頁](https://gitee.com/mo-li-gong/msu2-series-usb-screen/raw/master/说明文档/使用及开发指南-MSU2系列可编程USB屏幕_20241102224357.pdf#page=15) | **系列判斷獲得口述支持，精確料號與 PCB 版次未知。** 12/3 口述頂標的 `CH32X 033` 與原廠設計採用的系列一致。USB 描述欄位無法讀出矽晶料號或 PCB 版次。在盤點範圍內未找到能歸屬目標板且讀清楚 MCU 頂標及 PCB 絲印的照片，也沒有廠商對應出貨紀錄。 |
| USB 描述 | 2026-10-11 歷史枚舉記錄 `1a86:fe0c`、產品字串 `CH32x035`、`bcdDevice=0x0100`。12/2 23:41–23:42 的 MCU-CONFIRM-04 被動查核中，`ioreg -r -c IOUSBHostDevice -l` 查到唯一 PID `0xFE0C` 裝置節點，VID `0x1A86`、`CH32x035`、`bcdDevice=0x0100`。IOUSB plane 的文字查詢另外佐證該 PID。XML 查詢失敗（exit 1），`system_profiler` 回傳空清單（exit 0）。WCH 官方 CDC 範例也採同一 VID/PID。 [WCH CDC 範例](https://github.com/openwch/ch32x035/blob/af1c85f9dada11d71ceaa8866b8874399567e97e/EVT/EXAM/USB/USBFS/DEVICE/SimulateCDC/User/usb_desc.c#L14-L29) | **僅確認各次枚舉的描述欄位。** 12/2 的計數以 `ioreg` 文字裝置節點為準。欄位一致無法確認兩次為同一實板，也無法判定 MCU、讀保護或韌體版本。 |
| MCU 讀保護 | 既有 USB 枚舉與顯示握手沒有保護欄位。墨砺指南印刷頁 4 的 WCHISPTool 示範勾選讀保護，反映該截圖的設定。WCH-Link 手冊分列查詢與變更保護。固定版 `wlink status` 會 attach，查詢程式註明會暫停 MCU，只有符合支援條件時才查保護，單一 `false` 無法排除未知回覆。CLI 在命令尾端安排 detach，先前查詢失敗可能跳過該路徑。 [墨砺更新示範](https://gitee.com/mo-li-gong/msu2-series-usb-screen/raw/master/说明文档/使用及开发指南-MSU2系列可编程USB屏幕_20241102224357.pdf#page=6) · [WCH-Link 手冊](https://www.wch.cn/downloads/WCH-LinkUserManual_PDF.html) · [固定版 attach／查詢實作](https://github.com/ch32-rs/wlink/blob/c77c4a92111e5a0ba5b1742707d36935896ac636/src/operations.rs#L118-L154) · [CLI 查詢與 detach](https://github.com/ch32-rs/wlink/blob/c77c4a92111e5a0ba5b1742707d36935896ac636/src/main.rs#L476-L502) | **未知。** 未取得目標板的已驗證查詢結果。備用板、探針型號與韌體、接點及供電配置尚未核實。 |
| 當前韌體身分 | 舊 checkout 2026-10-10 實機 trace 收到 `00 4d 53 4e 30 31`，並記錄 `MSNCN` 送出與 echo。10-11 最小握手再次記錄 `firmware_banner=1`，而 `MINI_160x80` 是主機選定型號。Session 將兩個 ASCII 數字解析成十進位整數。 [歷史驗證摘要](../msu2_macos_app/VALIDATION_zh-TW.txt) · [Session 實作](../msu2_linux_v0_3/src/session.cpp#L130) | **歷史協定已觀察，現行 build 未知。** 未找到把 `MSN01` 或 `bcdDevice` 對應到墨砺 release、原始映像或雜湊的資料，亦無法從舊紀錄證明目前板上映像未變。 |
| 相符原廠還原映像是否存在 | 重查墨砺 Gitee 公開 `master`，7 節點，`truncated: false`；發行 API 為空。指南印刷頁 4 的更新畫面出現 `MSU2_MINI_Firmware_V1.1` 檔名線索。以此名稱再搜尋，未找到可核實的公開下載或雜湊。作者 LITE 頁的 MCU 映像對應 LITE；Reset 附件用途仍待作者確認。第三方 1.0.9 是採 FE0D 的獨立實作。 [墨砺公開檔案樹](https://gitee.com/api/v5/repos/mo-li-gong/msu2-series-usb-screen/git/trees/master?recursive=1) · [發行 API](https://gitee.com/api/v5/repos/mo-li-gong/msu2-series-usb-screen/releases) · [LITE 作者頁](https://oshwhub.com/einx/msu2_lite_pcb) · [第三方協定](https://raw.githubusercontent.com/hsushjk/Open_MSU2_MINI/74d3c6309fe6b454471d49c04b0ff4deec7abdca/PROTOCOL.md) | **未確認存在與實板相符的映像。** 此結論限查閱的公開範圍，供應商私下出貨或服務檔案待查。 |

## 2026-12-03 補記｜量產品標示

使用者口述手上量產品可見 `MoriAteliers`、`MN:MSU2M24Q3`、`RISC_V-48MHz`。口述板號與墨砺 v1.10 指南第 15 頁 PCB 底部仿真圖的 `MN:MSU2M-24Q3` 近似匹配，口述字串在 `MSU2M` 和 `24Q3` 之間少一個連字號（`-`）。同頁原理圖 U1 標示 `CH32X033F8P6`。使用者所述標示位於實物何處、實物印字是否確實省略連字號，仍未經照片核對。 [墨砺指南 Mini 硬體頁](https://gitee.com/mo-li-gong/msu2-series-usb-screen/raw/master/说明文档/使用及开发指南-MSU2系列可编程USB屏幕_20241102224357.pdf#page=15)

QA1n 在新舊兩個 checkout 及 `Projects` 搜尋，未找到可歸屬手上實板且能清楚辨識標示的照片。QA2n 查閱網路來源，未找到清晰的量產板實拍。原廠頁面的 PCB 底部圖為仿真圖。口述與設計圖的相似度提供板型比對線索，實板版次仍待確認。

### MCU 頂標口述

使用者更正後的口述為 `WCH CH32X 033 FAPb 832674611`。最後兩碼字形仍不明，依口述至少不是 `4`。先前讀值 `832674644` 已作廢。目前只有口述，尚無可核對字形的照片。

WCH 的 CH32X035／X033 共同資料手冊列出 `CH32X033F8P6`，封裝為 TSSOP20。QA2n 在已查閱的官方資料中未找到頂標對照或尾碼解碼規則。`FAPb` 可能是對 `F8P6` 的字形誤讀，目前僅是待照片核對的視覺假說，尾碼用途亦未知。口述的 `CH32X 033` 與墨砺原理圖採用的系列一致，使手上實板採用 CH32X033 系列的判斷更有依據。實板的精確料號、讀保護狀態與現行韌體仍未知。 [WCH 官方資料手冊下載頁](https://www.wch-ic.com/downloads/CH32X035DS0_PDF.html) · [WCH 共同資料手冊料號表（鏡像）](https://ch32-riscv-ug.github.io/CH32X035/datasheet_en/CH32X035DS0.PDF#page=2)

## 驗證順序

1. 先取得能綁定目標板的正反面與 MCU 頂標清晰照片，記錄 PCB 絲印及可辨識的版次。印字模糊、照片歸屬不明或與供應商資料衝突就保留未知。請供應商依版次及出貨紀錄提供現行版本對照，並確認指南截圖的 V1.1 與哪些 PCB 版次相符，再提供原廠還原檔來源、適用版次、SHA-256、涵蓋範圍及復原程序。沒有明確板型對應的檔案不進入驗證。
2. 若另行安排實機，先核對指定測試者、`cu`／`tty` 雙別名的持有者與共用 serial guard，確定唯一目標和獨占時段。第一輪只記錄已連線裝置的 macOS USB 枚舉，例如將 `ioreg -r -c IOUSBHostDevice -l` 原始結果存到受限本機檔，再按同一節點比對 VID/PID、產品字串及 `bcdDevice`，保留命令、時間與退出碼。不開序列埠、不送握手或進 ISP；枚舉結果仍只提供描述欄位。若裝置無法唯一識別或仍被占用，停止並保留原狀。 [實機交接規則](HANDOFF_zh-TW.md)
3. 保護查詢另作備用板前置驗證。先確認相容備用板、原理圖與安全接點／供電、探針及韌體版本、固定工具與查詢入口，並用已知狀態基準核對回傳與接上、離開後恢復正常的行為。探針的可能暫停或重啟需先核准，目標板保持未 attach。未確認查詢無擦寫或自動更新、讀保護回覆不明、拒讀、警告、要求解鎖，或備用板無法正常恢復時停止。排除解除保護、擦除、寫入、變更 option bytes 及工具自動更新。 [WCH X035 參考手冊 §20.5.4（鏡像，X033 適用性仍待確認）](https://ch32-riscv-ug.github.io/CH32X035/datasheet_en/CH32X035RM.PDF#page=249)

已完成公開來源與歷史紀錄查核，以及 12/2 23:41–23:42 的被動 USB 枚舉。該次未開啟序列埠或重做握手，探針 attach 與韌體讀回均未進行。測試者獨占和探針配置仍待核實。
