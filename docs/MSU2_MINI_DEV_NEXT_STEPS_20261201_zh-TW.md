# MSU2 Mini DEV｜技術交接與下一步

更新於 2026-12-01。Pair 測試以 `36d2b84383984eb83e12b5f84e6428c1fcaa8042` 為準。逐輪命令、時序、雜湊、原始證據位置與 DEV 回覆見[完整技術交接](history/2026-12-01_DEV_TECHNICAL_HANDOFF_zh-TW.md)。工具和外部研究詳見[外部證據](MSU2_MINI_EXTERNAL_EVIDENCE_20261201_zh-TW.md)。

## Pair 逾時目前查到哪裡

- 相同凍結 CLI、Pair 全幅、24 FPS、診斷等級 2。內建 bars 與 bars PPM 各送出 360 幀、0 錯誤。固定 moving tick 0 PPM（A1）送出 3 幀後，第 4 個 18 B window 寫入成功返回，等待 3.001 秒、RX 0，未開始第 4 幀 payload。逐幀變圖與 `source=image` 本身都不足以解釋這組結果。前 3 幀兩種 bars 共送 100,800 B，A1 為 98,856 B，且第 4 個 window 時點接近。單輪、起始裝置狀態未證與編碼負載差異仍限制歸因。
- 離線已證明 bars PPM 和內建 bars 的 RGB565、window、payload 與 Session writes 逐 byte 相等。獨立解碼器能由 bars／tick 0 的 100 頁分別還原原 RGB565。實機韌體如何處理這些 bytes、晚到資料與裝置狀態仍未知。
- bars PPM 從串流起始至末幀送完 15.038865 秒。主機送出約 23.94 幀/s、804,316 payload B/s（含 window 的主機命令為 804,747 B/s）。假設本機為 USB Full-Speed bulk，規範線速 12 Mbit/s、理想 bulk 資料上限 1,216,000 B/s，該輪主機 payload 約為上限的 66%。端點配置、USB 交易實際用量及 LCD 更新率待量測。`02 03` 是主機在 payload 前匹配到的 window 回覆前綴，3 秒計時屬應用層，USB 封包 ACK／NAK 與重試由底層處理。依[診斷欄位說明](DIAGNOSTICS_zh-TW.md)重算時，另列逾時等待、來源佇列取代及 USB／光學量測。

## QA 與恢復的執行順序

1. 另行指派 QA，以同一凍結 CLI、相同起始處理，重跑固定 tick 0 PPM。若此案重現，再用同為 `--input` 的 bars PPM 做互換順序短輪次（tick 0→bars、bars→tick 0），各輪間固定至少 30 秒，記錄是否重插、接觸裝置或握手失敗。沿用 15 秒、Pair 全幅、priority off、ACK 3000 ms、診斷 2、診斷首錯即停。保存 source/frame ID、前 1–3 幀已完成資料、總幀數、bytes、經時和 RX，對照組至少跨過各重現樣本的曝露量。只有受測內容在反向順序仍出現可重複差異時，才提升內容或編碼負載假說。若順序翻轉或首幀前即失敗，優先追查初態。B1 動態輪仍待做，只有在靜態對照後仍需判別相位切換時才加入。
2. 另案補 Controller 假傳輸測試。先成功發全幅及差分，再讓下一個 window ACK 逾時。斷言無失敗幀 payload、清畫面參考、關 Session／fd／lease、有停止或禁用重連時不重開。啟用時以同一已識別裝置完成 MSN／MSNCN 握手，丟棄握手前過期畫面，選新幀全幅重建，主機完成後才建立差分依據。加晚到 ACK、握手失敗、全幅寫入失敗、退避中 Stop／耗盡預算案例。關埠或重握手後裝置解析器狀態尚未知，尤其 ACK 遺失或 payload 部分寫入時，不可原封重送 window、payload 尾段或差分。
3. 日常運作用有限重連。首錯停止保留給診斷。驗收提案為代表性長跑至少 100 萬個一般 window，應用 ACK 逾時 ≤10／百萬。可恢復事件（同一裝置仍可取得、未由使用者停止）中 ≥99% 主機成功全幅，並另報排除事件、樣本數與未恢復數。逾時判定至首次全幅送完 P95 ≤3 秒，另量使用者看到的中斷時間與恢復首個完整畫面，光學抽驗同一幀覆蓋全幅且無殘區、錯色。這些為待核定目標。可靠度需代表性負載和足夠事件，故障注入與自然事件各自報告。

## MCU 映像來源與離線比對

| 來源 | 檔名／格式與適用範圍 | 本輪判定 |
| --- | --- | --- |
| [墨砺 MSU2 系列原廠庫](https://gitee.com/mo-li-gong/msu2-series-usb-screen)、[公開檔案樹](https://gitee.com/api/v5/repos/mo-li-gong/msu2-series-usb-screen/git/trees/master?recursive=1)、[原廠指南來源紀錄](../reference/public_research_20261010/SOURCE.txt) | 指南涵蓋 0.96 吋 160×80 的 MSU2 Mini，亦涵蓋 1.54 吋 MSU2。本輪檢視公開檔案樹找到指南 PDF，未找到可供本機 Mini 恢復的原廠 MCU `.hex`／`.bin`，型號相符的檔名、版本與雜湊均未取得。 | 向供應商依 PCB 版號與原始韌體版本索取映像、適用表與回復方式。現有 `FE0C` 同 VID/PID 的資料只能輔助比對。 |
| [Open_MSU2_MINI_FW 1.0.9 發行](https://github.com/hsushjk/Open_MSU2_MINI_FW/releases/tag/1.0.9)、[發行資產 API](https://api.github.com/repos/hsushjk/Open_MSU2_MINI_FW/releases/tags/1.0.9) | 第三方 `MSU2M-24Q3`、CH32X033F8P6、ST7735S 160×80。可取得 [msu2_proto_fw.hex](https://github.com/hsushjk/Open_MSU2_MINI_FW/releases/download/1.0.9/msu2_proto_fw.hex)（Intel HEX，57,294 B）與 [msu2_proto_fw.bin](https://github.com/hsushjk/Open_MSU2_MINI_FW/releases/download/1.0.9/msu2_proto_fw.bin)（裸 BIN，20,366 B）。標籤指向 `e33fed2dcfe07445c97aaa6c80cd4c1fb2f4e361`。 | 可作同板獨立實作的離線參考。它用 `FE0D` 與 `OPMSU/OKMSU`，現有 `FE0C/MSN` 上位機不相容。不可直接刷入目前裝置當原廠還原或 ACK 修補。[適用板與刷寫界線](https://github.com/hsushjk/Open_MSU2_MINI/blob/74d3c6309fe6b454471d49c04b0ff4deec7abdca/FLASHING.md) |
| [墨砺 MSU2_LITE 開源主板](https://oshwhub.com/einx/msu2_lite_pcb) | 作者列出 `MSU2_LITE_Firmware_V1.0.hex` 作為 MCU 映像，另列 `MSU2_LITE_Flash_V1.0.bin` 為外部 Flash 資料。適用 1.47 吋 320×172 的 MSU2_LITE／朔月派 RISC_V 核心板。作者頁附[軟體包來源](https://pan.baidu.com/s/1-91g8g3odr-O2U_PRQXNHQ?pwd=einx)，包內檔案未下載核驗。 | 不同板型。兩檔都不可直接刷入 Mini。HEX 只列為同產品族的離線參照候選。 |

第三方 1.0.9 對應提交記載：USB EP3 在主機完成 configuration 前先送 greeting，曾讓端點 busy 卡住，裝置列舉後序列埠無聲。這是獨立韌體的握手前案例，可作檢查 USB 狀態機的線索。本機 A1 已握手且送完 3 幀，現有資料未建立共因。[1.0.9 對應提交](https://github.com/hsushjk/Open_MSU2_MINI_FW/commit/e33fed2dcfe07445c97aaa6c80cd4c1fb2f4e361)

發行 API 公布的 SHA256 為 HEX `27b632aaeff20525aa79534102a06f992dd4e573bf2e020619b389fef663d448`、BIN `f7aef9e59f306b6d7dd4a2ade72273c285663363cd7c992b4b2c4b775a1e4e67`。這是來源提供的雜湊，尚未用下載檔獨立計算。

1. **先比檔案。** 在 `results/` 保存原始檔、URL、tag／commit、板號、取得日期、size 和 `shasum -a 256`。Intel HEX 驗證 record checksum、資料範圍、擴充地址、間隙及重疊，先保留地址映射。裸 BIN 沒有基址，按該映像的 linker map、上游文件或讀出範圍確立基址。以地址交集做逐段 hash 或 `cmp`，缺頁、保留區與明確的填值分別記載。全檔 hash 不同可能來自格式、映射、填值、工具鏈或版本，不能單獨判定硬體相容性。[GNU objcopy 格式與填補說明](https://sourceware.org/binutils/docs/binutils/objcopy.html)
2. **再比行為線索。** 分別比 reset／vector、USB descriptors、`MSN/MSNCN` 等字串及用到的 USB、LCD SPI／DMA、NOR 初始化與解析程式。核對交叉引用與板級腳位。兩份獨立實作可能根本不共用程式碼。描述符或指令常數相同只作定位線索，不能證明 Pair ACK、重設或恢復語意相等。若只有第三方檔，先比較其 HEX／BIN 並輸出地址與覆蓋表，原廠比對保留待補。
3. **現有韌體讀出另案處理。** 先核對板照、料號、JP1 接點、探針與讀保護。WCH-Link 搭配 `wlink dump -o/--out` 是候選，讀取可能暫停 MCU。若拒讀或提示解除保護，停止，解除會擦掉主程式 Flash。若另獲授權讀成功，記錄地址／長度、探針／工具版本，做兩次獨立讀回與雜湊，比對後離線保全。Flash dump 不涵蓋外部素材、系統區或未讀的 option bytes，也尚未驗證可還原。[wlink 變更紀錄](https://github.com/ch32-rs/wlink/blob/main/CHANGELOG.md)、[WCH 參考手冊 §20.5.4](https://ch32-riscv-ug.github.io/CH32X035/datasheet_en/CH32X035RM.PDF#page=249)
4. **MCU 燒錄須有回復條件。** USB ROM ISP 的 WCHISPTool 或 WCHISPTool_CMD 用於 program／verify。對應晶片、板號、映像、地址、設定與恢復來源都須吻合。本輪公開來源檢視未找到可確認供本機 Mini 還原的原廠映像，持有可讀 dump 也須先在相容備用板驗證回復。App 寫圖的 P25D80 外部素材 Flash 走獨立路徑。[工具、CMD 組態與素材 Flash 證據](MSU2_MINI_EXTERNAL_EVIDENCE_20261201_zh-TW.md)

本輪完成來源整理和離線比對設計。映像未下載驗算，未讀出 MCU、進 ISP、執行 WCH-Link、刷寫或驗證回復。
