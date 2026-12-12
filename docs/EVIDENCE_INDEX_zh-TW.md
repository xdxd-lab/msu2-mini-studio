# 證據索引與公開界線

2026-12-12 [七版歷史測試來源樹重建](evidence/2026-12-12/legacy-trees/README_zh-TW.md)記錄四個分支端點與三個中間版本的重建方式及證據限制。

2026-12-12 [已交付本機 checkout／refs 整理完成](evidence/2026-12-12/LOCAL_CHECKOUT_CLEANUP_zh-TW.md)；[FOLLOWUP-r3 patch 與 helper 實際內容保存](evidence/2026-12-12/remaining-sources/README_zh-TW.md)。另見[r3、外部 QA 50 份副本與三個舊分支清理完成紀錄](evidence/2026-12-12/REMAINING_CLEANUP_zh-TW.md)。

2026-12-11 [來源封存處置補記](evidence/2026-12-11/README.md)：固定1007的GitHub實取與兩組各289來源payload／內部symlink重建PASS；原tar位元、headers／順序、mtime／xattr／resource fork／AppleDouble不承諾還原。[2026-12-12 C兩tar已精確清理](evidence/2026-12-12/README.md)，2檔／12,551,168邏輯bytes，獨立post-audit通過；原封存位元及metadata不可還原。另見[A／B已完成紀錄](evidence/2026-12-11/AB_CLEANUP_COMPLETION_zh-TW.md)：648一般檔／45,455,988 bytes＋2symlink，原摘要EXECUTING欄位保留不改，以journal終態及獨立核驗判定。

2026-12-10 舊文字 raw 紀錄：[逐輪集合與來源界線](evidence/2026-12-10/README.md)。公開私有精確清單的集合 hash、去識別結果及未知來源限制；原固定9,605檔文字已清，獨立QA1核驗PASS，圖片、source、probe binary 與 MCU 不納入。另見[完成紀錄與下一批artifact／實際來源保存](evidence/2026-12-10/legacy-artifacts/README.md)，artifact清單是歷史候選快照，A／B與C均已按各自精確清單清理。

2026-12-09 建置清理紀錄：[精確清單、完成結果與證據界線](evidence/2026-12-09/README.md)。列出兩批例行 build 的歷史精確清單、第一批執行結果與第二批恢復後核對，並區分 root 缺原執行紀錄的界線。[raw／source 群組方案](evidence/2026-12-09/RAW_SOURCE_GROUP_PLAN_zh-TW.md) 僅公開安全群組 metadata；目前預設摘要、來源與群組 hash 落地後處理舊原件，原始 manifest／CSV／log 不公開。[30 分鐘 fake 長跑 raw-only 集合](evidence/2026-12-09/RAW_LONGRUN_SET_zh-TW.md) 記錄首批私有精確清單 digest 及已完成的 5 檔清理；原清單保留歷史快照，已刪 raw 無法重算。

## 2026-12-08 新增公開摘要

[12/8 離線 Flash 與診斷資源驗證摘要](evidence/2026-12-08/README.md) 收錄 `22cc551` 的 30 分鐘 diagnostics level 1 結果、`1a59f3a` 的 fake Flash 一般／sanitizer 驗證，以及 `8af7bef` 的直接短測與同 head CI。這是去識別化文字摘要，沒有發布原始 CSV、日誌、執行檔或本機路徑；不能在乾淨 clone 中由此重算完整量測。各 SHA、同 blob 對應、追記退出碼與缺少原始 stdout／stderr 的限制均保留於摘要。

12/8當時原件包括長跑的 samples／summary／診斷及事件日誌、事後補記與雜湊清單、凍結 probe，以及 Flash 正常／sanitizer 和整合候選的驗證記錄；新增摘要當時未刪除原件。**2026-12-11狀態補記：** 後續已按公開精確集合清理長跑五份raw及9,605份舊文字，詳頁首12/9、12/10完成紀錄；不能將本段歷史留存敘述當作原件目前均仍存在。probe及expanded已完成另一批A／B精確清理，兩tar已另按C精確集合清理，原量測不能由摘要或hash重算。未選原件仍依其適用保留規範處理。

更新補記：2026-12-01。本頁說明[現況](STATUS_zh-TW.md)中各項結論的證據放在哪裡、哪些已公開（去識別化精選副本）、哪些只留在原工作機器，以及接手者如何取得或重做。下方 11/18 清單保留歷史原貌；新增 Pair24 三輪原始資料仍只在本機 `results/macos/pair_01_20261201/`，Git 目前只保存[PM 經驗交接](history/2026-12-01_PM_PROJECT_HANDOFF_zh-TW.md)、[DEV 技術報告](history/2026-12-01_DEV_TECHNICAL_HANDOFF_zh-TW.md)與[外部研究](MSU2_MINI_EXTERNAL_EVIDENCE_20261201_zh-TW.md)的摘要、來源及判讀界線，無原始 CSV、RX、可執行檔或 MCU 映像。乾淨 clone 不能從摘要重算三輪結果；需向原機器取得相應目錄和雜湊清單。

## 公開與未公開

| 在 Git（公開） | 只在原工作機器的 `results/`（未公開） |
|---|---|
| 程式、測試、建置與驗證腳本、合成測試圖 | 完整原件：未經替換的實機 CSV、`diagnostics.csv`、`events.log`、stdout／stderr 與其他輪次 |
| [`evidence/2026-11-17/`](evidence/2026-11-17/pack/README.md)：經審核的去識別化精選副本與逐檔 MANIFEST | 去識別化腳本（含原件路徑） |
| 現況摘要、判讀邊界與本索引 | 凍結 App／CLI 及其 SHA256 清單、實驗命令與前後檢查輸出 |
| CI 設定與公開 run 結果 | 審核紀錄、團隊交接訊息、離線探針與其建置產物 |

## 已公開的精選副本

| 目錄 | 內容 |
|---|---|
| [`evidence/2026-11-17/pack/`](evidence/2026-11-17/pack/README.md) | 02 的 11/17 Raw30／60 兩輪（命令、exit、stdout、events、diagnostics、stream CSV）與 QA1 更正附記；06 attempt_004 報告與更正；01a 報告（文首標示共用鎖敘述不成立） |
| [`evidence/2026-11-17/history/`](evidence/2026-11-17/history/README.md) | 11/12 至 11/15 的 02、05、06、07 報告與審閱，共 10 份；只是當時結論，數字不能由這些檔案重算 |

每包的 `MANIFEST.csv` 逐檔記錄原件與輸出的 SHA256、位元組數及替換規則；`SCAN.txt` 為殘留敏感資訊掃描。未替換的檔案輸出 SHA 等於原件；替換過的檔案（如 `diagnostics.csv` 的 `rx_hex` 遮蔽）需取得原件才能逐位元組核對。各包 README 為公開說明，不列在 MANIFEST 中。這些副本提交後不再改寫；更正以新增附記或新日期目錄處理。

## 未公開的完整原件

以下保留歷史原件政策；2026-12-09 明確選定的離線 raw-only 集合改依頁首連結的精確方案處理，其餘原件不由該集合推定可清理。

`results/` 已列入 `.gitignore`。完整原件不公開的原因：其中含本機路徑、帳號與其他應用程式的視窗中繼資料，也含未經整理的失敗輪次；這些檔案保留做為追溯依據，**不刪除、不改寫**，也不因被忽略而視為可清理。

因此，11/17 Raw30／60 的主機送幀數可由公開的 `diagnostics.csv` 依 `stream_begin` 原點重算；11/18 的 05、12 兩輪只公開現況摘要，原件未收錄於 Git；其他實機數字對乾淨 clone 而言是**可依程序重做、但不能從 Git 重算**的結果。凍結 App／CLI 只公開 SHA256，不公開檔案。需要重算時，向原機器擁有者索取指定實驗目錄，並核對檔案清單與 SHA256；缺少原始檔的摘要不能當成可重算的量測。

## 實驗目錄對照

目錄名稱相對於原工作機器上的 `results/macos/`，只用於向原機器擁有者索取對應資料，不代表可從任何公開位置取得。代號對應現況的待辦表。

| 代號 | 目錄 | 內容 | 已知缺口 |
|---|---|---|---|
| 02 | `msu2_02_direct_20261117/raw30`、`raw60` | 11/17 CLI 桌面 Raw 30／60：命令、前置檢查、exit、stdout、stream CSV、diagnostics、events | 執行中的 SHA 清單、部分事後輸出、flock 執行中狀態與權限狀態未保存；無前景守門 |
| 01（12/1） | `pair_01_20261201/first_hardware/`、`next_control/hardware/A1/`、`bars_ppm_control/hardware/bars_ppm_01/` | 三輪 Pair24 實機：內建 bars、固定 moving tick0 PPM、bars PPM；各輪凍結 CLI 雜湊、命令、前後 owner 檢查、CSV、diagnostics、events 與報告；另有離線逐位元組 probe | 原件未公開，未量 LCD 光學 FPS；各內容一輪，不足以做逾時率或根因歸屬 |
| 02 | `msu2_02_20261115/` | 11/15 GUI Raw30 | App 在前景、時長不受控 |
| 02 | `msu2_02_foreground_20261116/`、`msu2_02_scene_20261116/` | 11/16 前景守門器與場景頁（工具與演練） | 沒有 MSU2 數據；不是測試結果 |
| 01 | `stream_trace_20261105/` | 11/05 Pair24：CSV、diagnostics、events、候選雜湊 | GUI 操作，沒有 shell 退出碼 |
| 01／02 | `msu2_01a_20261115/` | 11/15 GUI Raw24 | 鎖目錄與外層不同 |
| — | `msu2_02_candidate_20261115/` | 凍結候選的建置命令、來源 commit／tree、SHA256、QA | 凍結 App 不得覆寫或重簽 |
| 05 | `msu2_05_scene_20261116/` | 場景頁與實機判準草案（未執行） | 無實機結果 |
| 06 | `msu2_06_resource_20261116/` | 120 秒 ASan／UBSan 資源採樣探針、輸出與更正附記 | 只限假傳輸與 ASan 環境 |
| 03／11 | `msu2_03_11_offline_20261116/` | 簽章與舊 App 保留集的決策清單 | 尚未執行清理 |
| 08 | `msu2_08_preview2_20261116/` | preview.2 發布前驗證、發布與回讀紀錄 | — |
| 12 | `msu2_09_handoff_20261114/` | 12 的離線審查與其他 QA 審核紀錄 | 11/18 前的離線判讀 |
| 05 | `msu2_05_noise_center3_raw_20261117/` | 11/17 noise／center3 首次嘗試 | 開埠前權限請求逾時，無串流輸出 |
| 05 | `msu2_05_noise_center3_raw_retry_20261118/` | 11/18 受沙箱限制環境的重試：命令、前後檢查、拒絕紀錄 | 開埠 EPERM，沒有送出任何幀 |
| 05 | `msu2_05_noise_center3_raw_retry_unsandboxed_20261118/` | 11/18 成功輪：命令、前後 SHA256、前後檢查、stream CSV、diagnostics、events、分析 | 單次；未量 LCD；截止期限路徑未觸發 |
| 12 | `msu2_12_solid_hardware_20261118/` | 11/18 solid／Raw／full／center3 實機輪與獨立重算（含 05 成功輪重算） | 單次；未量面板閃爍或保持性 |
| 12 | `msu2_12_closeout_20261118/` | 12 觸發條件的適用性與實機最小條件 | 寫於實機輪之前 |
| 01／05 | `msu2_01_05_analysis_20261118/` | 01 逾時與 05 略過的唯讀分析，區分觀察與推論 | 未執行任何新實驗 |
| 07 | `msu2_07_recheck_20261117/` | 生命週期矩陣測試、runner、watchdog、突變對照、報告 | 假傳輸；無 flash／download 情境 |
| 07 | `msu2_07_logfix_20261117/` | PR #9 候選的驗證輸出、patch 與報告 | 驗證摘要的部分步驟名稱標錯，報告內附對照 |
| 11 | `msu2_11_cleanup_20261118/` | 兩批移入垃圾桶的前置檢查、逐份移動紀錄與雜湊 | 紀錄含本機路徑，回復時依紀錄逐份核對 |
| 03／11 | `msu2_03_11_offline_20261116/` 內 11/18 檔案 | 31 份 App 重掃、分組風險與存取狀態更新 | 盤點當時狀態，移動後以清理紀錄為準 |

更早的調查原文見[歷史索引](history/README.md)，其中的絕對路徑與命令屬當時背景。

## 重做一輪實機短測的最低紀錄

為讓結果能被其他人審核，每輪至少保存：

1. 來源 commit／tree，以及凍結 App／CLI 在執行前、執行中、執行後的 SHA256。
2. 完整命令與環境變數（含 `MSU2_SHARED_LOCK_ROOT`、`MSU2_DIAGNOSTICS`）、開始／結束時間、退出碼、stdout／stderr。
3. 執行前後兩個序列埠別名（cu／tty）與鎖檔的 owner 檢查原始輸出，以及確認沒有其他 MSU2 程序的輸出。
4. 該輪的 `stream_*.csv`、`diagnostics.csv`、`events.log` 原檔，以及畫面內容的說明（桌面是否變化、使用哪個內建來源）。

鎖檔在程序結束後仍會留在磁碟上，檔案存在或內含舊 PID 不代表仍被占用；以當下 owner 檢查為準。停止條件、序列埠擁有權與凍結規則見[交接入口的實機規則](HANDOFF_zh-TW.md#實機工作規則)。

公開摘要只寫數字、條件與判讀邊界，不放本機絕對路徑、帳號、其他應用程式名稱或視窗標題。
