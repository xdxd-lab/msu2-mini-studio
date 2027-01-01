# 現況與待辦

## 2027-01-01 顯示回覆異常停送

[共用核心與 App](ARCHITECTURE_zh-TW.md)已啟用保護，沒有關閉選項。Pair、Raw、局部更新及單張圖片都先檢查殘留，每窗僅接受期限內從首碼起吻合的 `02 03 07 00 00 00`。握手、開窗或傳輸失敗時停止，取消待送畫面並釋放連線。即使之前開啟自動重連，也須手動核對原裝置、重新連線，再送新全幅。無唯一識別的裝置鎖停後須重新啟動 App。以三批實機讀取重播產品 Session，正常完成的 13 輪 3,962 窗在開窗後的回覆判斷誤停 0，曾成功的 39 次握手與 2 段閒置廣播（各 294 B）全數通過，A1 停在第 208 窗。當時工具會先清空輸入且未留紀錄，開窗前殘留檢查的誤停率未知。重播工具與逐窗結果留在本機 `results/guard-impl-20270101/`。錯誤計數與資料保存範圍見[診斷說明](DIAGNOSTICS_zh-TW.md)。

**實機維持全停。** 本次沒有加入送前掃描。尚未確認不同韌體的六碼相容性、長時間閒置後系統輸入佇列若截斷廣播是否造成誤停、實機誤停率、效能與 LCD，無法排除靜默錯位或外觀正確的舊 ACK。已開始的寫入不能撤回，未證明逾時根因已修正或 Flash 安全。

## 2027-01-01 顯示串流離線保護方案

[歷史複核與離線重播](MSU2_MINI_GUARD_PLAN_20270101_zh-TW.md)顯示，10/31 已有未知回覆，原文未保存，無法確認與第三批 A1 同因。可核對的 Raw 至少 4,266 幀（2,682 幀確認全幅，1,584 幀範圍未明），另有 899 次局部更新未報開窗逾時，仍不能排除靜默錯位。

建議每窗核對首筆完整六碼，異常即停送並阻止自動續跑。三批 4,449 窗重播中，A1 可提前一窗停，正常完成輪的可見回覆誤停 0/3,962 窗。清空前殘留未知，外觀正常的舊回覆仍會漏判。完整 Flash 格式掃描會攔下 Pair、Raw 全幅樣本各 2/13 張。以上是實作前的模型結果。

## 2027-01-01 開窗 ACK 實機對照

[三批實機結果](MSU2_MINI_PAIR_ACK_RESULTS_20270101_zh-TW.md)中，第一批 Pair A 12/12 輪逾時，B 串流 0/2。等 10 秒或降到 12 FPS 仍重現。前幀寫完約 5.1 秒後讀到 MSN01。重開後 B 主機完成 2/2，LCD 未知。

[第二批](MSU2_MINI_PAIR_ACK_TEST_PLAN2_20270101_zh-TW.md)同圖交錯時 Pair 2/2 輪逾時，Raw 0/2。正常播完 B 後靜置也在約 5.1 秒讀到 MSN01。全批 10 個逾時窗前一幀均為 32,952 B、末段 12 B，兩因素尚未分離。

[第三批切段對照](MSU2_MINI_PAIR_ACK_TEST_PLAN3_20270101_zh-TW.md)第 6 輪 B2 握手回送逾時，已關埠全停。5 輪串流共 617 窗、4 次逾時。A1、A2 末段改為 60 B 仍逾時，反向對照未完成。A1 第 208 窗有兩筆未知 RX，只有前四個位元組符合頁提交偏移 2 B，未證實錯位。三批固定圖未見 Flash 擦除或提交前綴，一般合成圖離線錯位掃描則可命中完整格式，未證實裝置執行。

## 2026-12-13 板型與 ChipID 證據

**尚未取得實板 ChipID。** 板號 `MSU2M-24Q3` 與主控頂標 `CH32X` 清楚，下一行較像 `033 F8P6`，判讀信心中等。與[墨砺開發指南的設計與板圖](https://gitee.com/mo-li-gong/msu2-series-usb-screen/raw/master/说明文档/使用及开发指南-MSU2系列可编程USB屏幕_20241102224357.pdf#page=15)交叉比對後，優先查證 CH32X033F8P6。不能據此把同板號所有批次都歸為同一料號。

| 線索 | 可判定範圍 |
| --- | --- |
| [WCH SDK 的 ChipID 表](https://github.com/openwch/ch32x035/blob/af1c85f9dada11d71ceaa8866b8874399567e97e/EVT/EXAM/SRC/Peripheral/src/ch32x035_dbgmcu.c#L96-L114) | 依 `0x1FFFF704` 的 32 位元值分類，`0x035A06x1` 對應 CH32X033F8P，`0x035706x1` 對應 CH32X035F7P。僅 `x` 這一位可變。表中模式不能證實完整訂購尾碼、板版或執行中的韌體。 |
| 被動 USB 觀察 | 三次取樣均見 `1A86:FE0C` 和產品字串 `CH32x035`。[WCH CDC 範例](https://github.com/openwch/ch32x035/blob/af1c85f9dada11d71ceaa8866b8874399567e97e/EVT/EXAM/USB/USBFS/DEVICE/SimulateCDC/User/usb_desc.c#L14-L29)也使用相同 VID/PID。描述字串不能排除 X033。 |
| 八腳晶片頂標 | 使用者讀到的 `P25Q80SU` 指向外部素材 Flash，不能推定主控型號或擦除設定。 |

**為何停在離線檢查。** [握手](../msu2_linux_v0_3/src/session.cpp)只從 MSN 回覆解析兩位版本，[素材讀取](../msu2_macos_app/src/flash.cpp)的三位元組位址限於外部 1 MiB，不能截短主控位址代入。[開啟序列埠](../msu2_linux_v0_3/src/transport.cpp)會設定 DTR/RTS，目前未找到可確認無副作用的 ChipID 查詢，因此本次未開埠。ISP 會中斷現行應用，所查的 [wlink 版本](https://github.com/ch32-rs/wlink/blob/97575ad4d1550b576774a5198a645124a3d07eda/src/operations.rs#L361-L388)讀取前也會暫停主控。遇拒讀即停，依[參考手冊 §20.5.4](https://ch32-riscv-ug.github.io/CH32X035/datasheet_en/CH32X035RM.PDF#page=249)，解除讀保護會擦除主區。

[離線檢查器](../scripts/offline/README.md)能比對給定的 ChipID、檢查 HEX 格式及主區界線、模擬素材鄰頁損失。下方歷史 V1.2 樣本預設因零基址遭拒，明示假設後可解析 21,832 B。這不證明實板映射正確，也不能把第三方樣本當成本板備份。續作條件見[開發交接](HANDOFF_zh-TW.md)。

## 2026-12-13 PR #27 合併與離線驗證

PR #27 已合併至 `main` 的 `47c2c97`。本次新增兩項 [MCU 離線檢查工具](../scripts/offline/README.md)及外部素材 Flash 的模擬測試，未改動 App 或共用核心。以下驗證結果依各提交紀錄列出。

- **合成 ChipID（`1f81aea`）。** [分類工具](../scripts/offline/chipid.py)比對 CH32X033／CH32X035 的七種 SDK 模式，只忽略位元 7..4。命令列測試通過 112 個正例與 13 個反例。工具無法驗證輸入來源，板上 MCU 確切型號與現行韌體仍未知。
- **Intel HEX（`8ff8f58`）。** [檢查工具](../scripts/offline/check_hex.py)預設要求資料從 `0x08000000` 起連續排列，限於 62 KiB CodeFlash 主區。工具檢查記錄長度、校驗和與位址邊界，分別計算原檔和解碼映像的 SHA-256。當時共通過 8 項 Python 單元測試及 8 項 HEX 命令列邊界檢查。兩份歷史檔案只有明示 `--assume-zero-alias` 才能解析。零基址映射仍未確認，格式通過也無法證明映像完整、相容、可啟動或可還原。MCU 韌體燒錄尚未實作。
- **外部素材 Flash（`4d6a9cf`）。** [獨立 test_flash](../msu2_macos_app/tests/test_flash.cpp) 的一般與 ASan／UBSan 測試均通過。假設擦除範圍向外對齊且不回填鄰頁，測試涵蓋五種擦除單位、九個案例。每案均成功讀回目標圖片的 25,600 bytes，但比對整份 1 MiB 模擬記憶體可見，從第 3826 頁開始寫入 100 頁時，4 KiB 擦除會多擦前 2 頁與後 10 頁。目標讀回成功無法證明鄰頁完好。實際晶片、擦除粒度、韌體回填行為及斷電後資料保存仍待實機確認。

## 2026-12-12 晚到 ACK 的離線對照

> 以下是當時只比對 `02 03` 並自動重連的行為。2027-01-01 起須完整六碼、不清空輸入、手動恢復，上述測試已隨之改寫。送窗後才到的完整舊 ACK 仍無法辨識。

假傳輸先讓 A 的 window 等待逾時，再讓 B 完成握手、清除輸入並寫出新 window。此時若只交付 A 的合成回覆 `02 03 07 00 00 00`，主機仍會匹配 `02 03` 並寫出 B 的 payload。[Session 測試](../msu2_macos_app/tests/test_session_trace.cpp)對照同樣內容的新回覆、跨兩次讀取的前綴、沒有回覆、不連續的前綴與清除前已到的舊回覆。單次輪詢暫無資料時，主機可在原期限內繼續等待。

[Controller 測試](../msu2_macos_app/tests/test_controller_edges.cpp)的 `pair-after-discard` 案例沿用同一假裝置識別。首次重連後，只交付舊回覆時，主機把新全幅記為已送出。完全沒有回覆時，該 window 等待逾時且沒有寫出 payload。兩案都由測試端指定回覆來源。主機的成功計數無法證明回覆屬於新 window、裝置收到資料或 LCD 已恢復顯示。實機是否出現這個時序與發生頻率仍待驗。

## 2026-12-11 合併與證據保全補記

PR15的head `de383189ddb3056652eae041b7a4d5740987f2ff` 已合併至main `8952053a874b4d9c86c175624df17271c9f4525f`；下方12/8『不代表PR已合併』及原件留存是當時快照。後續指定的[長跑五份raw](evidence/2026-12-09/RAW_LONGRUN_SET_zh-TW.md)與[舊文字集合](evidence/2026-12-10/legacy-artifacts/OLD_TEXT_CLEANUP_COMPLETION.md)已清理，原量測不能由摘要重算；[probe／expanded／tar來源保全補記](evidence/2026-12-11/README.md)記錄遠端來源重建PASS；[A／B已清648一般檔＋2symlink](evidence/2026-12-11/AB_CLEANUP_COMPLETION_zh-TW.md)，原摘要mode仍EXECUTING而journal已完成post-audit，原始紀錄保留不改。[C兩tar已於2026-12-12精確清理](evidence/2026-12-12/README.md)，共2檔／12,551,168邏輯bytes，獨立事後核驗通過，原tar位元及metadata不能由來源payload還原；PR16（head `f84cdc75da97b8b99055df4349eb77f847d2ffc2`）已合併至main `23a10e909337dcf9726098e372916d95b45de2bd`。歷史測試仍歸原SHA，不因合併變成main直接做過30分鐘長跑或實機驗收。

## 2026-12-08 離線驗證補記

- **Flash 與資源探針。** [PR #15](https://github.com/xdxd-lab/msu2-mini-studio/pull/15) 的 `8af7bef` 在本機完成一般離線套件、文件檢查與 level 1 的 3 秒假傳輸 probe；同 head 的 GitHub CI 另通過一般與 ASan／UBSan 套件。此處是該 SHA 的驗證快照，不代表 PR 已合併或後續 head 已驗。
- **30 分鐘診斷長跑。** 原來源 `22cc551`、diagnostics level 1 的假傳輸長跑送出 54,001 幀，1,800 筆 active 樣本完整，診斷 written 702,023、overflow／write-failure loss 均為 0；RSS 後 25 分鐘每秒樣本維持 10,567,680 bytes，解構後 FD／thread 回到 4／1。未觀察到中斷或恢復，不證明無洩漏或實機恢復能力；原始 stdout／stderr 未分別保存，exit 0 與前後狀態／雜湊是工具結果追記。
- **Flash 界線。** `1a59f3a` 的本機一般及 sanitizer 離線套件通過完整 fake memory 鄰域、112 頁測試專用備份重播，以及取消邊界。這不是產品還原功能、真實擦除粒度或斷電持久性驗收。原長跑及本機 sanitizer 分別保留原 SHA 歸屬，與整合候選同 blob 的關係見[12/8 去識別摘要](evidence/2026-12-08/README.md)；原始 results 與凍結執行檔留本機，乾淨 clone 不能由摘要重算原量測。

## 2026-12-05 進度與待驗

- **已合併。** [PR #11](https://github.com/xdxd-lab/msu2-mini-studio/pull/11)（`62a65f9`）整合 Pair window ACK 逾時恢復、診斷 writer overflow、Flash 讀回取消及 MCU 研究頁。[PR #12](https://github.com/xdxd-lab/msu2-mini-studio/pull/12)（`66d2a24`）補同一串流觸發診斷 overflow 與 Pair 逾時恢復的整合案例，以及 ACK 證據界線。[PR #13](https://github.com/xdxd-lab/msu2-mini-studio/pull/13) 將 MCU 備份、實板及韌體候選研究合併至 `main` 的 `6a542d195ddf8b55f2e4cb5f2df58ce86ac73b65`，PR head `911c936` 的兩項離線 CI 均通過。
- **離線驗證。** Pair 逾時後同識別裝置重連與全幅重建、診斷 overflow 後持續送幀及排空，以及素材 Flash 寫入 100 頁後於讀回第一頁取消，均由假傳輸或假 Flash 驗證。主機用於判斷 ACK 的 `02 03` 前綴本身無交易識別，實機完整回覆格式及晚到 ACK 能否可靠歸屬仍未知。
- **MCU 與素材 Flash。** V1.2 是第三方保存的 HEX，已下載至 Git 忽略的本機結果目錄。檔案 61,435 bytes，SHA-256 為 `13f522369e715c5de557fa149402cb0e1269dfa60461fe6e33117eb039d2b7ff`，Git blob 與來源樹相符。Intel HEX checksum 全數通過，解碼後 21,832 bytes 位於 `0x0000–0x5547`，連續且無重疊。V1.1 有第三方記錄的 HEX 與解碼指紋。板上 MCU 精確料號、讀保護、現行 build、相符原廠出廠映像與可還原性仍未知。口述 `P25Q80SU` 對應外部 SPI NOR 的候選料號，其內容與 MCU 內部程式分屬不同儲存區。 [MCU 確認報告](MSU2_MINI_MCU_CONFIRM_20261202_zh-TW.md) · [備份可行性調查](MSU2_MINI_MCU_BACKUP_SURVEY_20261202_zh-TW.md)
- **本機資源探針。** 未推送分支 `dev/diag-resource-integrate-20261202`（`635c697`）收錄已有離線量測的探針。單輪 120 秒使用假來源與假傳輸，關閉診斷與 sanitizer，送出 3,601 幀，ACK 逾時與傳輸錯誤均為 0。RSS 起點／取樣峰值／解構後為 8,503,296／10,043,392／9,994,240 bytes，約一秒區間的 CPU 平均峰值為 4.72%。FD 與執行緒在解構後回到起點 4／1，disconnect 後假傳輸與租約均已釋放。原始單輪資料留在本機 `results/diag06-resource-probe-20261202/qa3-final2/evidence/`，長期資源穩定性仍待驗。
- **仍待實機／正式驗收。** 最新版本的 USB 裝置識別、LCD 畫面與更新率、Pair ACK 逾時後實際恢復及晚到回覆、素材 Flash 寫入、真實磁碟故障、長時間運行及正式 App 均未驗收。既有被動 USB 枚舉只記錄裝置描述欄位。

## 2026-12-02 補記（保留原快照）

最新補記：2026-12-02。下方 11/18 的表格保留為當時快照；此處列出之後的新證據與工作方向。產品仍是原生 macOS 工程開發版本，MCU 韌體讀出／寫入尚未實作或實測。完整來龍去脈見 [PM 經驗交接](history/2026-12-01_PM_PROJECT_HANDOFF_zh-TW.md)、[DEV 技術原回報](history/2026-12-01_DEV_TECHNICAL_HANDOFF_zh-TW.md)、[DEV 下一步](MSU2_MINI_DEV_NEXT_STEPS_20261201_zh-TW.md)與[外部來源研究](MSU2_MINI_EXTERNAL_EVIDENCE_20261201_zh-TW.md)。

12/2 RECOVERY-01 加入串流故障後的[裝置識別與影格恢復門檻](ARCHITECTURE_zh-TW.md#顯示回覆與手動恢復)。待實機確認 USB 識別是否可取得、逾時後首張新全幅是否可見，以及長時間恢復率。自動重連與前綴判斷已於 2027-01-01 改為手動恢復與完整六碼，仍無法辨識恰好在新 window 等待時抵達的舊 ACK。

12/2 已完成：PR #11 合併至 `main`（基底 `62a65f9`），包含 Pair ACK 逾時恢復、診斷 overflow 控制 seam／假傳輸案例、Flash 讀回取消測試及 MCU 研究文件。後續本機假傳輸整合案例讓同一 Pair 串流在 writer flush gate 阻塞時累積診斷 overflow，之後觸發 window ACK timeout、以同一識別裝置重連並繼續送幀；檢查成功送出計數、錯誤分類、停止／disconnect 與診斷排空計數。這些是離線測試觀察，不是實機恢復率或 LCD 顯示驗收。尚未驗：實機 USB identity 可用性、真實裝置逾時後畫面、舊 ACK 恰落新 window 等待區間、診斷真實磁碟故障與長時間運行。

Pair ACK 的證據界線（12/2 當時，現行判準見本頁首節）：可確認主機以 `02 03` 前綴判斷 ACK，而此前綴本身不含交易識別；裝置實際完整回覆格式及其餘位元組是否帶有可識別資訊尚未確認。因此，清除輸入佇列後、在新 window 等待期間收到的回覆，來源目前無法由現有證據判定。本輪不變更協定；取得完整回覆證據後再評估。

| 2026-12-01 新證據／方向 | 目前判斷 |
| --- | --- |
| Pair24 全幅、priority off、凍結 `36d2b84` CLI | 內建 bars 與相同位元組的 bars PPM 各成功 360 幀／15 秒；固定 moving tick0 PPM 完成 3 幀後，第 4 個 window ACK 約 3 秒、RX 0 而失敗。三輪只證明主機端行為；原始資料在本機 `results/macos/pair_01_20261201/`，未上傳 Git。內容、起始狀態與韌體根因未定，LCD FPS 未量。 |
| 逾時後恢復 | 2027-01-01 起首錯即停並鎖停，由使用者手動連線，再送新全幅。這是疑慮未排除前的保護，會犧牲原本可自行恢復的連線。實機恢復率、晚到 ACK、LCD 與長時間運行均未驗收。 |
| MCU 韌體 | 已找到原廠與第三方 ISP 寫入工具，以及 WCH-Link／`wlink dump` 候選讀出路徑；目前沒有接上的 debug probe、保護狀態判讀、已保存的現有 MCU 程式或核實可還原映像。主控映像與外部素材 Flash 檔需分開，先離線核對格式、來源、目標晶片及協定，再討論任何寫入。 |
| 遠端與工作樹 | 12/1 研究頁已發布至 GitHub `main` 的 `f633cc5`。本機 `AGENTS.md` 有此前未提交修改，整理時保持原樣。新交接文件的 commit／同步狀態以實際 Git 查核為準。 |

以下為 2026-11-18 原有狀態快照。`Info.plist` 標示 0.2.0（build 2），不是已通過正式發行驗收的版本。當時待辦以代號 01–12 逐項追蹤；原始證據的位置與公開界線見[證據索引](EVIDENCE_INDEX_zh-TW.md)，過程中的技術經驗見[經驗整理](LESSONS_zh-TW.md)。

11/18 團隊工作於當日收束。下方舊表的「未辦」指當時沒有指派中的執行者；12/1 新觀察以上方補記為準。文件中的實驗建議只是提案，實機短測須另行安排獨占裝置的測試者。

## 可重現的軟體基線

| 項目 | 狀態 |
|---|---|
| 來源 | `main` 於 `121d050`（PR #9 合併）。PR #7、#8 為交接文件與去識別化證據；PR #9 為 07 的拒絕事件記錄修正 |
| CI | [main push run 44116691862](https://github.com/xdxd-lab/msu2-mini-studio/actions/runs/44116691862) 通過；同一 commit 的 [macOS 26 手動 run 44160187032](https://github.com/xdxd-lab/msu2-mini-studio/actions/runs/44160187032) 通過建置、離線套件、ASan／UBSan 與 hardware driver 連結；driver 未執行 |
| 原始碼預覽 | [`v0.2.0-preview.2`](https://github.com/xdxd-lab/msu2-mini-studio/releases/tag/v0.2.0-preview.2)：prerelease、只有 GitHub 自動產生的原始碼封存、沒有 App 附件。之後沒有新 tag |

離線套件使用假傳輸及影像來源，不開啟裝置或擷取桌面。

## 2026-11-18 當時的最新實機證據

11/17–11/18 的實機輪次都使用同一個本機凍結候選（App／CLI），以 `e9c5f58` 相同的 tree 建置；凍結檔本身不在 Git 中。該候選**不含** PR #9，實機結果不涵蓋拒絕事件記錄修正。11/17 兩輪的去識別化日誌見[證據包](evidence/2026-11-17/pack/README.md)；11/18 兩輪只公開本頁摘要。數字是主機送出量，不是 LCD 實際更新率。

| 日期／條件 | 已觀察 | 判讀邊界 |
|---|---|---|
| 11/18 CLI，內建 `noise`、Raw、center3、目標 30 FPS、30 秒（05） | exit 0。901 個時槽：初始全幅 1、center 送 300、right 送 300、left 送 299 且略過 1；ACK 逾時與傳輸錯誤 0。各區最大更新間隔：center 138 ms、left 181 ms、right 114 ms。唯一一次略過緊接在一次 59.6 ms 的 center 寫入之後（平常約 20 ms） | 單次觀察。略過符合既有忙碌保護（上一時槽耗時 ≥0.9 週期即略過下一側區），不是新缺陷；30 FPS 下側區截止期限（`side_dirty_deadline`）一次都沒有觸發，修正本身在實機上仍未執行過 |
| 11/18 CLI，內建 `solid`、Raw、`--full`、center3、目標 30 FPS、30 秒（12） | exit 0，center3 已啟用。同一連線內閒置重新驗證（idle renewal）5 次、全部成功，間隔約 4.5 秒，每次約 0.6 秒；每次之後送一個全幅，連同初始全幅共送 6 幀。其餘區域時槽皆 unchanged；ACK、握手、傳輸錯誤 0 | stdout 的 `reconnects=5` 是同一連線的 idle renewal，序列埠只開關各一次，不是重連。`dropped=88` 等於等待影格取代次數，約為 5 次 renewal 期間的阻塞，不是擷取遺失。未量 LCD 閃爍或面板保持性 |
| 11/17 CLI，桌面 Raw 全幅，目標 30 FPS，22 秒（02） | exit 0；握手失敗、ACK 逾時、傳輸錯誤、重連皆 0。正式窗以 diagnostics 中 session 的 `stream_begin` 時間戳為原點（不是記錄開始時間），取 [+3, +19) 秒；16 秒送 378 幀，約 23.6 幀／秒；每幀 39,018 B，payload 寫入平均約 41 ms，ACK 約 0.9 ms | 單次觀察；桌面像素未固定。部分執行中雜湊與事後輸出缺漏，見證據索引 |
| 11/17 CLI，同上，目標 60 FPS（02） | 同樣無錯誤；同一正式窗送 383 幀，約 23.9 幀／秒。`events.log` 的等待影格取代（`waiting_frames_replaced`）為 793 次（30 FPS 為 141 次），另有 1 次擷取時槽錯過 | 目標加倍沒有提高送出率；每幀約 40 ms 寫入時間與約 24 幀／秒上限相符，但 USB、驅動、裝置或面板的根因未定位 |
| 11/15 GUI，桌面 Raw 全幅 24 FPS，18 秒 | 送出 440 幀，無 ACK 逾時 | GUI 與外層使用不同鎖目錄，不算合格的共用鎖試驗 |
| 11/15 GUI，桌面 Raw 30 FPS | 送出 1584 幀，無 ACK 逾時 | App 本身留在前景、串流長度不受控，不能作 30／60 對照 |
| 11/05 Pair，全幅、目標 24 FPS（01） | 成功 36 幀後下一個 window ACK 等待約 3 秒逾時；逾時期間 RX 0 bytes，也沒有裝置閒置時通常會出現的 banner | 根因未知；之後重新開埠可握手，不代表逾時當下可恢復 |
| 10/31 Pair，全幅、目標 28 FPS（01） | 兩輪都在等待 window ACK 時逾時。[重新插拔後的試次](history/STREAM_DIAGNOSTIC_RESULTS_20261031_zh-TW.md)成功送出 50 幀，下一次等待期間收到 210 B。[啟用接收分類的試次](history/handoff/README_交接入口_20261105.md)成功送出 56 幀，下一次等待期間收到 12 B。 | 與 11/05 的前兆及 RX 特徵不同，不能當作同一機制；未知內容未保存，無法分類 |
| 10/17 素材圖片下載 | 曾完成唯讀下載 | 不代表擦寫、相鄰資料保留或斷電持久性已驗收 |

11/17 兩輪的共同限制：沒有前景守門，桌面內容未固定；螢幕錄製權限沿用先前狀態，未另行記錄；CLI 結束時印出的 `host_fps=0` 是停止後的快照，不採用；序列埠鎖（flock）的執行中狀態未保存，只有前後 owner 檢查。stdout 的 `dropped` 是來源 frame ID 缺口（見 `controller.hpp` 的 `Snapshot`），與佇列取代定義不同，即使數值相同也不混用。

11/18 的 05 第一次嘗試在受沙箱限制的執行環境中開埠即被系統拒絕（EPERM），沒有送出任何幀；在允許存取裝置的環境重跑才得到上表結果。這是執行環境限制，與產品或螢幕錄製權限無關。11/16 曾以外部瀏覽器視窗作為受控畫面，因視窗幾何不穩定而在開埠前停止，之後改用內建來源。

## 待辦

| 代號 | 問題 | 狀態 | 現況與下一步 |
|---|---|---|---|
| 01 | Pair ACK 逾時與恢復 | 實機全停 | 已離線重播。待確認供應商回覆規格、解析器復原條件與保護方案取捨。切段、Raw 均未驗證為修正。LCD 與 App 重連未知。 |
| 02 | 桌面 Raw 30／60 對照 | 未辦 | 11/17 已有單次直接對照（見上表）。重複性、固定內容下的比較與 LCD 端量測仍未做 |
| 03 | 簽章與升版授權 | 未辦 | 本機沒有穩定 Developer ID 身分；ad-hoc 重建後螢幕權限可能需重新授權。短期只使用單一凍結 App。取消 08 的 App 安裝包不改變這一項 |
| 04 | 素材 Flash 寫入 | 未辦 | 未驗收；只曾完成唯讀圖片下載。下一步需指定可犧牲資料，驗證擦除語意、讀回、相鄰資料、取消、備份還原及斷電後持久性；現有離線測試不足以代替 |
| 05 | center3 側區公平性 | 部分驗證 | 11/18 實機 30 FPS 一輪未見側區持續飢餓；唯一一次略過屬既有忙碌保護設計，不列為新缺陷。修正加入的側區截止期限在實機上尚未觸發過。若要驗證修正本身，提案以相同命令改為 60 FPS 跑 30 秒，判準：截止期限觸發次數 >0、left 最大更新間隔 ≤1.5 秒、錯誤 0。60 FPS 下側區約每秒更新一次屬「有上限的低頻」，是否可接受為產品決定 |
| 06 | 資源與診斷穩健性 | 未辦 | 假傳輸下的診斷故障測試，以及 `e9c5f58` 上 120 秒 ASan／UBSan 資源採樣已完成，threads／FD 在結束後回到起點。ASan 下的記憶體數字不能作洩漏判讀；真實磁碟故障、非 ASan RSS／CPU 與長時間實機測試未驗，不宣稱無洩漏 |
| 07 | close／disconnect 請求邊界 | 部分完成 | 以假傳輸在 normal、ASan／UBSan、TSan 下跑選定交錯與隨機壓力，沒有看到請求或 lease 遺失、重複 close、busy 卡住或資料競爭。發現的使用者可見缺口（close 期間被拒的請求不留痕跡）已由 PR #9 修正為寫入 `events.log` 與診斷事件。未辦：close 期間讓 UI 顯示「中斷中」或排隊重連屬產品決定；flash／download 中斷線、真實序列埠與 AppKit 顯示未驗 |
| 08 | 發行 | 取消（App 安裝包） | 依使用者決定，不再製作 App 安裝包、公證或附件發布；原始碼預覽維持現狀。儲存庫根目錄仍沒有涵蓋整體的 LICENSE，授權範圍未決定，見[發布準備](RELEASING_zh-TW.md)。日後若要對外散布 App，需重新開項 |
| 09 | 交接文件 | 完成 | 交接入口、文件索引、本頁、證據索引與經驗整理已在 Git；11/17 精選證據與 11/12 至 11/15 歷史報告的去識別化副本收錄於 `docs/evidence/2026-11-17/`。完整原件與凍結 App 仍只在原工作機器，不刪除 |
| 10 | macOS 26 離線 CI | 完成 | 最新 `main`（`121d050`）的 macOS 26 手動 run 通過（見基線）。仍是按需執行的離線 CI，不代表 macOS 26 實機驗收，見[說明](MACOS26_CI_zh-TW.md) |
| 11 | 本機舊 App 清理 | 部分完成 | 11/18 盤點 31 份舊 App，其中 19 份逐份驗簽、確認沒有開啟中的檔案、比對完整 bundle 雜湊後移入垃圾桶，可依本機移動紀錄逐份回復；垃圾桶未清空。其餘 12 份（凍結候選、實驗證據與待定項目）仍在原處。是否永久刪除或繼續清理需逐項授權 |
| 12 | 靜止時的閒置重握手 | 實機已觀察，行為不變 | 觸發條件是「整幀計畫非空、但 4.5 秒內沒有任何裝置交換」，只出現在 `--full`＋分區（如 center3）＋靜止內容；Raw 全幅＋priority off 每幀都送，不會觸發。11/18 實機一輪：同一連線 5 次 idle renewal、6 個全幅（見上表）。代價約每 4.5 秒一次握手加一個 39 KB 全幅。現行行為保留；是否延長門檻或握手後不送全幅屬產品決定，需先有裝置閒置逾時與面板保持性證據 |

軟體修復與新實驗分開安排，避免為了調高顯示數字改變量測定義。來源取得、處理、主機更新和 LCD 顯示的區別見[速率定義](../msu2_macos_app/docs/STREAM_METRICS_zh-TW.md)；診斷欄位見[診斷說明](DIAGNOSTICS_zh-TW.md)。
