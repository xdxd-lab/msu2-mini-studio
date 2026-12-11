# A／B 精確清理完成紀錄

2026-12-12後續狀態：[C兩tar已另批清理](../2026-12-12/README.md)。下方A／B完成時兩tar保留、尚待授權的敘述為12/11歷史快照；本頁A／B計數不變。

2026-12-11補記。A批probe與B批展開來源副本已依各自固定私有清單分批處置。本頁公開去識別結果與證據hash；原始逐檔清單、含本機路徑的record／journal及私有QA紀錄不公開。既有[probe逐檔hash／UUID](../2026-12-10/legacy-artifacts/PROBE_FILES.csv)、[展開來源群組](../2026-12-10/legacy-artifacts/EXPANDED_SOURCE_GROUPS.csv)與候選CSV保留清理前歷史快照，不能當成目前存量。

## 執行與完成判定

兩批使用相同runner，SHA256為 `c46b1e2915fe994f3bbe738c6830fb9bb2d8309fb1135ed42ab4d9bfa2e6f1c3`；命令參數分別為 `--set A --execute --confirm-delete A`、`--set B --execute --confirm-delete B`。執行者回報兩批程序均exit 0、結果 `EXECUTION_COMPLETE`。A的退出碼來自當次執行者回報；B亦有執行後QA1報告。本次唯讀稽核直接檢查持久化日誌與目前檔案狀態，不由journal倒推出作業系統退出碼。

| 批次 | 原一般檔 | 原邏輯bytes | symlink | journal intent／unlinked | post-audit缺席／仍在 |
| --- | ---: | ---: | ---: | ---: | ---: |
| A：8組probe，含外部QA的probe-08 | 32 | 34,433,780 | 0 | 32／32 | 32／0 |
| B：兩組展開來源副本 | 616 | 11,022,208 | 2 | 618／618 | 618／0 |

合計648個一般檔、45,455,988邏輯bytes，另2個symlink；共650個選定路徑缺席。這不是先前A／B／C合計650個一般檔的全部完成：C批另2個tar、12,551,168 bytes尚保留，沒有計入本次已清bytes。邏輯大小不是APFS實際釋放空間。

兩份原始 `execution-A-record.json`、`execution-B-record.json` 的 `mode` **仍為 `EXECUTING`**。這是執行前建立的摘要欄位，runner沒有在結束時回寫它；本次原樣保留，不改成完成或重新產生日誌。兩份對應journal均有 `batch_started`、完整逐項 `unlink_intent`／`unlinked`，最後一筆為 `post_audit`，`error=null`、`errors=[]`、仍在目標數0、受保護項3。完成結論依這些事件與獨立逐路徑核驗，不以摘要單一欄位判定未完成或逕行重跑。本次沒有修改runner或產品程式來處理這項欄位限制。

| 私有原始紀錄（只公開檔名及SHA256） | SHA256 |
| --- | --- |
| execution-A-record.json | `aa60b4cb18dfe734bfb87b3d59e013a3817fc658b3546190c3f574a8bc599be6` |
| execution-A.jsonl | `907c7083c87a0a9415757bec712f61872cf1e440843c2fde932e57050ec91b91` |
| execution-B-record.json | `226a4846c626c1ff98fb89520d3c4756f9fc59603425b46d2c09ed5c00dcd217` |
| execution-B.jsonl | `4d954c7116bc065c4d1a65b16dae7d6fc61b107a32f6654f4909edfc7e42da88` |

hash僅識別私有紀錄，不能讓沒有原件的讀者重算其內容，也不能還原已刪binary或metadata。record包含執行前完整目標與基線；journal記錄實際動作，不將兩者混為同一份完成摘要。

## 獨立核驗與時間線

B執行後的QA1報告記載按私有manifest重建選集並逐項核驗：616個一般檔及2個symlink全缺席，106個目標父目錄保留。當時A32仍符合其基準，兩tar及helper均保留。該報告的成功CI run `48603770882` 對應固定證據commit `1007fa24a569b4aa15d988ccd202d602575efe47`，不能當成後續PR16 head的CI。

A曾在程序啟動前被自動審查拒絕；理由為暫停指示未被明確解除，並非刪除途中失敗或單純未選確認。其後使用者明確解除A組暫停並授權32檔，經正常審查後執行；沒有拆批或間接繞過拒絕。A完成後的第一份獨立Luna結果僅保存為協作工具回覆，沒有另稱存在磁碟QA報告。A授權沒有擴大到C或PR合併。

本次另由獨立驗證代理唯讀對照A／B固定清單、record與journal，檢查所有選定路徑缺席及兩tar／helper保護基準；核驗通過：A32／32及B618／618選定路徑全缺席，兩tar與helper的size／hash均符合保護基準。這是事後核對，不補造原先執行stdout／stderr或缺少的QA報告。原始record及journal保持上述hash不變。

## 已失去及仍保留的能力

A清理後失去8組凍結binary與原UUID符號化所需的原件；公開來源、hash及UUID不能重建相同binary、工具鏈或原量測。B清理的是可恢復來源的冗餘展開副本，含其中`.git` metadata；公開恢復承諾不包含`.git`或原封存metadata。B精確選集中的48個 `manual_test_kit/images`、1,162,722 bytes是與tar及遠端重建樹逐檔相符的來源測試素材，已包括在B計數內；不表示其他圖片、raw或可能實機畫面可刪。

兩tar、helper、未選圖片／可能實機畫面、MCU／韌體、其他source及branch refs不由本次完成狀態推定已清或可整組移除。先前已清長跑五份raw、9,605份舊文字及其他build批次不再計入本次數量；本輪沒有重跑120秒／1800秒測試、產品驗收或操作硬體。

C的來源保存與原tar位元／metadata損失見[封存處置補記](README.md)。遠端來源重建通過只滿足來源保全條件，C仍須具體對象授權、當前hash／類型／連結與占用預檢，以及獨立完成紀錄；本頁沒有執行C或合併PR16。
