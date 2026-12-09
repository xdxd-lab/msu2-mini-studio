# 30 分鐘 fake 長跑：首批 raw-only 集合紀錄

本頁沿用 [raw／source 方案](RAW_SOURCE_GROUP_PLAN_zh-TW.md)，固定一批原件的集合識別，僅公開去識別摘要及 hash；不公開原始逐檔 manifest、CSV／log 內容或來源封存。集合摘要已隨 PR16 的 `659b36c3593c1220e46d3da0b6f10135d8ea3a9c` 公開；2026-12-09 QA1 完成下述精確集合清理。本次文件更新只補記完成狀態，沒有再次刪除、推送或合併 PR。

## 來源與已觀察結果

2026-12-08 單輪 1800 秒，來源為 `22cc551324f3c1f0dff5b610da4085ae872a12d1`；moving pattern、目標 30 FPS、FakeTransport 即時 ACK、diagnostics level 1、非 sanitizer。不是實機 USB／LCD 測試，也不是 `8af7bef` 或 main 的直接長跑。

- 最終送出 54,001 幀、1,789,768,182 wire bytes；應用層 ACK timeout 與 transport error 均為 0。fake 空資料短等待不是應用層 ACK timeout；本輪沒有串流故障／恢復事件，不能推定已驗恢復能力。
- RSS 基線 8,667,136 bytes，active 取樣峰值 10,567,680 bytes，後 25 分鐘每秒樣本固定於該值。每秒區間 CPU 峰值 3.09202%；active FD／thread 固定 7／4，解構後回到 4／1，disconnect 後 fake transport／lease 均釋放。單輪離散採樣不能證明無洩漏或更長期穩定。
- 最終 writer 記錄 702,023 個一般事件，lost_full／lost_after_failure／write_failed 均為 0，begin／end 成對，末批排空。未注入 overflow 或真實磁碟故障。

退出碼 0、完整命令、來源及執行檔前後 hash 為完成後依工具回傳追記。原 stdout／stderr 未分別存檔，stderr 無法獨立還原；既有 checksum 清單亦為事後建立。清理前的集合核驗證明當時原件符合該清單，不能回溯證明執行時完整狀態，亦非重跑量測。

## 精確集合與 hash 定義

集合 ID：`longrun-dl1-1800s-20261208-raw-v1`。私有清單只含該次 evidence 根下五個一般原始輸出：診斷 CSV、串流 CSV、資源樣本 CSV、事件 log、文字摘要；共 **5 檔、49,743,913 邏輯 bytes**（約 47.44 MiB）。probe binary／dSYM、source／patch／封存、父層事後執行紀錄及 unknown 全部排除，不以整個實驗目錄作為刪除集合。

私有 manifest 為 UTF-8、無 BOM、LF 換行的 CSV，標頭依序為 `relative_path,size_bytes,sha256`。路徑相對於本次 evidence 根，使用 `/`，按 UTF-8 路徑位元組排序；大小為十進位邏輯 bytes，逐檔 SHA256 為小寫十六進位。所有欄位無需 CSV 引號，每列含末尾 LF。**集合 hash 是這份固定 manifest 的檔案 SHA256**，不是 payload 串接 hash，也不是舊混合群組 hash：

`d556136942a12022fcfe71f658474f4b8c8c9c1de2f3f9c02323b816faa5da0a`

原逐檔路徑與 manifest 留私有，公開頁只給集合 ID、數量、大小與 digest。公開紀錄可識別既有集合，但沒有 manifest／原件就不能獨立重算集合 hash。

## 核驗、清理條件與能力損失

2026-12-09 QA3 逐檔重算大小／SHA256，五檔均與既有 checksum 清單相符；均為一般檔案、link count 為 1，沒有 symlink 或其他檔案類型，manifest 自身 digest 核驗通過。`lsof +D` 掃描退出碼為 1，stdout／stderr 皆空，未列出匹配開啟檔案；此快照不能絕對證明無占用，也不保證後續無人開啟。此段為清理前核驗快照；完成狀態見下節。

本集合採用的清理條件為：公開並核對紀錄後，執行者按私有精確集合重核逐檔路徑／size／SHA256／類型／連結／占用，失配跳過，保留父目錄與清單外物件，不整組刪除。其他歷史 run 尚未固定於本集合，不因本輪 fake 來源推定其他 run 也為 fake。

依目前僅摘要＋hash 的預設，此集合已清理，GitHub 不保留原始 CSV／log，已失去由這五檔重算 CPU／RSS 趨勢、逐幀與診斷事件時序、獨立重新判讀原始資料的能力。hash 無法重建原件，摘要不等於可重算資料。本批原件已刪，不能再由本集合製作 raw 上傳副本；其他尚存集合若選擇上傳，須另做內容去識別與審核。真實 USB、LCD、磁碟故障、裝置中斷恢復及 Flash 斷電持久性仍未驗。

## 2026-12-09 實際清理結果

依 QA1 留存的本機執行紀錄（`LONGRUN_RAW_CLEANUP.md`），刪前五個目標均通過一般檔案、非 symlink、link count 1、大小及 SHA256 核驗，私有 manifest digest 與上列相符。`lsof -nP +D` 退出碼 1，stdout／stderr 空，僅表示該快照未列匹配開啟檔案。

已刪 **5 檔、49,743,913 邏輯 bytes**；刪後依清單逐檔核對 **5/5 原路徑不存在**。只移除已空的 controller log 子樹，evidence 父目錄仍在且為空；相鄰事後執行紀錄、原 checksum 清單及私有 manifest 保留。其他輪次、source 及 probe／build 不在此執行範圍。邏輯 bytes 不代表 APFS 的精確可用空間增量。

私有 manifest 及既有公開 CSV／群組快照保留原歷史數值與 digest，不改寫成當前容量；它們記錄已刪集合，不能再當作原件仍存的證明。上述完成數字來自執行紀錄；本次文件核驗可另確認路徑現況，沒有重跑長跑或由已刪 raw 重算結果。原始量測已無法由這五檔重新計算，既有結果是保留摘要及清理前核驗紀錄。
