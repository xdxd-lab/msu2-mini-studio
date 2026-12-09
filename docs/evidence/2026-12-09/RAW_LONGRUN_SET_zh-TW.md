# 30 分鐘 fake 長跑：首批 raw-only 集合紀錄

本頁沿用 [raw／source 方案](RAW_SOURCE_GROUP_PLAN_zh-TW.md)，固定一批原件的集合識別，僅公開去識別摘要及 hash；不公開原始逐檔 manifest、CSV／log 內容或來源封存。本次只準備文件候選，沒有刪除原件、推送或合併 PR。GitHub 紀錄落地並核對前不得清理原件。

## 來源與已觀察結果

2026-12-08 單輪 1800 秒，來源為 `22cc551324f3c1f0dff5b610da4085ae872a12d1`；moving pattern、目標 30 FPS、FakeTransport 即時 ACK、diagnostics level 1、非 sanitizer。不是實機 USB／LCD 測試，也不是 `8af7bef` 或 main 的直接長跑。

- 最終送出 54,001 幀、1,789,768,182 wire bytes；應用層 ACK timeout 與 transport error 均為 0。fake 空資料短等待不是應用層 ACK timeout；本輪沒有串流故障／恢復事件，不能推定已驗恢復能力。
- RSS 基線 8,667,136 bytes，active 取樣峰值 10,567,680 bytes，後 25 分鐘每秒樣本固定於該值。每秒區間 CPU 峰值 3.09202%；active FD／thread 固定 7／4，解構後回到 4／1，disconnect 後 fake transport／lease 均釋放。單輪離散採樣不能證明無洩漏或更長期穩定。
- 最終 writer 記錄 702,023 個一般事件，lost_full／lost_after_failure／write_failed 均為 0，begin／end 成對，末批排空。未注入 overflow 或真實磁碟故障。

退出碼 0、完整命令、來源及執行檔前後 hash 為完成後依工具回傳追記。原 stdout／stderr 未分別存檔，stderr 無法獨立還原；既有 checksum 清單亦為事後建立。此次集合核驗證明當前原件符合該清單，不能回溯證明執行時完整狀態，亦非重跑量測。

## 精確集合與 hash 定義

集合 ID：`longrun-dl1-1800s-20261208-raw-v1`。私有清單只含該次 evidence 根下五個一般原始輸出：診斷 CSV、串流 CSV、資源樣本 CSV、事件 log、文字摘要；共 **5 檔、49,743,913 邏輯 bytes**（約 47.44 MiB）。probe binary／dSYM、source／patch／封存、父層事後執行紀錄及 unknown 全部排除，不以整個實驗目錄作為刪除集合。

私有 manifest 為 UTF-8、無 BOM、LF 換行的 CSV，標頭依序為 `relative_path,size_bytes,sha256`。路徑相對於本次 evidence 根，使用 `/`，按 UTF-8 路徑位元組排序；大小為十進位邏輯 bytes，逐檔 SHA256 為小寫十六進位。所有欄位無需 CSV 引號，每列含末尾 LF。**集合 hash 是這份固定 manifest 的檔案 SHA256**，不是 payload 串接 hash，也不是舊混合群組 hash：

`d556136942a12022fcfe71f658474f4b8c8c9c1de2f3f9c02323b816faa5da0a`

原逐檔路徑與 manifest 留私有，公開頁只給集合 ID、數量、大小與 digest。公開紀錄可識別既有集合，但沒有 manifest／原件就不能獨立重算集合 hash。

## 核驗、清理條件與能力損失

2026-12-09 QA3 逐檔重算大小／SHA256，五檔均與既有 checksum 清單相符；均為一般檔案、link count 為 1，沒有 symlink 或其他檔案類型，manifest 自身 digest 核驗通過。`lsof +D` 掃描退出碼為 1，stdout／stderr 皆空，未列出匹配開啟檔案；此快照不能絕對證明無占用，也不保證後續無人開啟。本頁不表示已清理。

發布後的清理須另由執行者依這份私有精確集合重新核對遠端紀錄、逐檔路徑／size／SHA256／類型／連結／占用；失配跳過，保留父目錄與所有清單外物件，不整組刪除。其他歷史 run 尚未固定於本集合，不因本輪 fake 來源推定其他 run 也為 fake。

依目前僅摘要＋hash 的預設，清除此集合後 GitHub 不保留原始 CSV／log，將失去由這五檔重算 CPU／RSS 趨勢、逐幀與診斷事件時序、獨立重新判讀原始資料的能力。hash 無法重建原件，摘要不等於可重算資料。若後續選擇上傳 raw 副本，須先另做內容去識別與審核。真實 USB、LCD、磁碟故障、裝置中斷恢復及 Flash 斷電持久性仍未驗。
