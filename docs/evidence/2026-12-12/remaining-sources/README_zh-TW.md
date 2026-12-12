# FOLLOWUP-r3 與 MCU helper 歷史內容保存

> 下文保留當時的盤點與保存狀態。後續處置見[清理完成紀錄](../REMAINING_CLEANUP_zh-TW.md)。

本頁保存 FOLLOWUP-r3 patch 與 MCU 研究 helper 的歷史實際內容，不是這些原件的清理完成紀錄。既有 A/B/C 清理與 PR15–18 已完成；r3 source／patch、helper、外部 QA 資料本輪均保留。

從 `62a65f9552ffc724185cd8a3330dc6f742512834` 取出乾淨的來源樹，在樹根用 `git apply` 套用 [原始 patch](followup-r3.patch.txt)。統一差異格式以一個空白標示空的上下文行。此目錄的 `.gitattributes` 僅為這份 patch 保留原始換行和行尾空白。依 [來源清單](R3_PAYLOAD.csv) 還原一般檔案權限，再核對 286 個一般檔的路徑、大小、SHA-256、權限與 1 個符號連結的目標。GitHub 的來源封存檔可能帶有不同權限。

另可在 `ad746beb8c0092e936a40eb8007493aaaf7606ef` 取得 patch 修改後的 `docs/STATUS_zh-TW.md` 與 `msu2_macos_app/tests/test_controller_edges.cpp`。重建範圍不含原始 `.git`、mtime、空目錄或其他檔案系統屬性。

`inspect.py.txt` 保存 MCU 研究 helper 原始 bytes；它是歷史分析方法，使用 Python 標準函式庫並讀取同目錄指定 HEX/BIN。本提案不包含 HEX/BIN 或裝置資料，不能單靠 helper 重現當時分析輸出，也不認證韌體或證明裝置可還原。保存為文字證據，不在本輪執行。

`PAYLOAD_SHA256.csv` 記錄兩份原件的 bytes、SHA256 與原 mode。須先完成本頁發布及從固定遠端 head 實取核驗，才能把這兩份原件與 source payload 列為清理候選；本地候選與 hash 本身不構成 GitHub 可還原性。

三個已交付 docs checkout 已另以正常 git worktree remove 處理，保留其父 results 證據，見[本機 checkout 與 refs 完成紀錄](../LOCAL_CHECKOUT_CLEANUP_zh-TW.md)。外部 QA checkout 的 ignored 資料、MCU/unknown/圖片與舊實驗 refs 各別處理，不能隨 source 或 worktree 整組移除。

原 patch 保留歷史原文，其中「wire ACK 沒有交易識別」不是新增的協定結論；目前僅確認主機採用的 ACK 前綴本身不含交易識別，裝置完整回覆格式仍未確認。`R3_PAYLOAD.csv` 記來源相對路徑、一般檔 bytes/hash/mode 與 symlink target，以供恢復 mode 及逐項核對；它不保存 `.git`、mtime 或額外 metadata。
