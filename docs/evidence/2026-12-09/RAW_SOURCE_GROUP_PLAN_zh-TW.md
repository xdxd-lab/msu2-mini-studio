# raw／source 群組摘要與處置方案

本頁及 [RAW_GROUP_SNAPSHOT.csv](RAW_GROUP_SNAPSHOT.csv) 只公開去識別群組 metadata，不含原始逐檔 manifest、本機絕對路徑、raw payload 或來源封存內容。CSV 為 LF，自身 SHA256 為 `6c586e2605c3944b71ec05153525234186b8c1d6d55b0075bcf2333171452f0f`。依使用者本輪指示，目前預設以去識別結果摘要、來源及群組 hash 留紀錄後處理本機舊非 main 原件，不公開原始 CSV／log；本次文件更新沒有刪除 raw 或 source。

## 歷史快照不是當前 raw 容量

2026-12-09 preflight 混合快照共 36 組、10,998 檔、796,283,368 邏輯 bytes。分類依既有 metadata，沒有重新讀取 payload 或重算全量原件 hash；分類也不是內容去識別或影像審查。

| 快照中的類別 | 檔案數 | 邏輯 bytes | 界線 |
| --- | ---: | ---: | --- |
| 第二批普通 build | 992 | 685,048,930 | 與第二批清單逐列 metadata 一致；恢復後均不在原路徑，不能再算成待清 raw |
| probe binary／符號 | 32 | 34,433,780 | 八個量測 probe 的例外，與普通 build／raw 分開 |
| source 封存／helper | 3 | 12,553,030 | 兩份 source.tar 加一個研究 helper，不混入日誌清單 |
| evidence payload | 9,922 | 61,144,838 | 可能含文字及圖片，未完成內容審查 |
| unknown／需個別判讀 | 49 | 3,102,790 | 48 檔屬 MCU／裝置背景，另 1 檔在 PR15 長跑群組 |

preflight 已排除 `.hex`／`.bin`、source 子樹與 patch／diff；不能把這些未列入物件視為已記錄或可隨群組刪除。公開 scope `root_results` 指主專案 results，`external_checkout_results` 指外部 QA checkout/results，`external_sibling_results` 指其兄弟 results；其中 root 不代表當次驗證來源為 main。部分背景群組使用別名，不能拿公開標籤直接拼成刪除路徑。

## 可公開摘要與原件分組

| 分組 | 組數 | evidence payload 檔案／bytes | 建議 |
| --- | ---: | ---: | --- |
| 歷史離線 | 22 | 8,930／10,257,125 | 公開 fake、來源可證／unknown、結果及缺口、群組 hash；raw 選項明確且紀錄落地後，按私有精確集合處理 |
| PR15 候選 | 3 | 991／50,886,589 | 可採已公開的 12/8 摘要，保持原實驗 SHA；不必無限等待合併才處理原件 |
| 狀態補記 | 1 | 1／1,124 | 公開必要狀態與 hash，避免直接上傳可能含帳號／路徑的原件 |
| MCU／裝置／背景 | 10 | unknown 48／3,102,266 | 摘取已知公開來源、方法、hash 與不確定性，裝置資料及研究副本個別判讀 |

來源未知或非最新 main 本身不是永久保留普通舊資料的理由，但公開摘要不能虛構當次 SHA 或成功結果。歷史群組須保留早期 FOLLOWUP timeout／編譯失敗、5e47 首次 normal 缺 exit、外部 FOLLOWUP 當次 source／command 不明等限制，不以後續成功倒填。

PR15 三組分別是：`resource-longrun-20261208` 的 `22cc551` 30 分鐘 diagnostics on fake 長跑；`flash-acceptance-20261208` 的 `1a59f3a` Flash normal／sanitizer；`offline-acceptance-candidate-20261208` 的 `8af7bef` 本機 normal／docs／3 秒直接短測。PR15 的公開摘要仍屬候選系列，不能改標為 main 或 de383189 的直接長跑。長跑原 stdout／stderr 未分存，exit／命令等為事後補記，摘要不能重算原始量測。

## hash 與兩種 raw 選項

`snapshot_group_sha256_declared` 引用原 group manifest，識別當時排序路徑、bytes 與逐檔 hash 的混合集合；不是去識別內容 hash，也不是清理後現況或純 raw 集合 hash。原始 manifest 與分類後逐檔索引仍留內部，不公開。

執行原件處置前，從私有索引選定 scope／group／用途，排除已處理 build、probe、source、未選 unknown 及 firmware，固定精確集合並另計該集合的 metadata hash。刪前核對實際 size／SHA／類型／連結／占用，失配跳過，不整組 rm。

- **僅摘要＋hash 後處理原件**：先公開摘要、來源界線、精確集合 hash 及能力損失，再按使用者選定範圍處理。GitHub 無法從摘要或 hash 還原、重算或重新判讀原始量測。
- **另上傳 raw 副本**：先審查選定文字與影像、做內容去識別，保存原／輸出 hash 與替換規則，只上傳審核副本；確認遠端後才處理選定本地原件。

目前採第一種方案；若使用者之後改選 raw 副本也上傳，再調整方案。CSV 的 `raw_choice_pending` 建議文字保留分組審查時點狀態，現行預設以本段為準，不構成無限等待 raw 選項或 PR15 合併的理由。本頁不是逐檔 raw／source 刪除清單：仍須固定精確集合、另計其 hash 並確認 GitHub 紀錄落地後才執行。本頁也不表示本機路徑／疑似人名已被替換。第三方 MCU 候選不能宣稱為 factory 備份或已驗可還原映像。

source.tar、patch／快照、helper、未推送 refs 不在本 raw 集合；如不需保留精確重建能力，可另以來源識別、差異及 hash 記錄後提出獨立清單，不因舊 SHA 無限期保留，也不將唯一手改來源誤當一般日誌。

2026-12-10 後續：[舊文字 raw 的逐輪精確集合候選](../2026-12-10/README.md) 另按 BUILD_DIR／run 與 metadata 固定私有清單及新的集合 hash；不沿用本頁混合快照 hash，該輪仍未刪原件。
