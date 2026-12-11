# 2026-12-09 離線證據與建置清理紀錄

本頁保存清理前精確清單與清理後實際結果。清單先隨 [PR16](https://github.com/xdxd-lab/msu2-mini-studio/pull/16) 公開於 `e6bf27686c577f439017278ba7eaa55584571c0e`，核對遠端 CSV 雜湊後，PM／QA1 依本輪授權完成下列例行建置檔清理。PR16 仍為 Draft，未合併。盤點使用假傳輸測試既有檔案，沒有執行產品、開啟硬體或新增量測。建置清理階段的原始輸出、CSV、日誌、來源快照／patch、備份及既有分析原先留本機；後續明確選定的長跑 raw-only 五檔已清理，見本頁末段連結，其餘不由此推定。摘要與雜湊不代替原件。

## Git 狀態

查核時 main 為 `5167f730961d2b78a8fab71e9e48d869621d4998`。PR15 為 open Draft，head `de383189ddb3056652eae041b7a4d5740987f2ff`；該 head 的 [CI run 48095557754](https://github.com/xdxd-lab/msu2-mini-studio/actions/runs/48095557754) 成功，含文件、語法、App／CLI、一般離線套件、ASan／UBSan 及硬體 driver 連結，driver 未執行。CI 沒有重跑本機 30 分鐘 probe，亦未實機驗證。

12/8 長跑來源仍為 `22cc551`，Flash normal／sanitizer 來源為 `1a59f3a`，整合候選直接短測來源為 `8af7bef`；不把這些歷史驗證改標成 main 或新 head。

## 清單與相對路徑

[BUILD_ARTIFACTS_SHA256.csv](BUILD_ARTIFACTS_SHA256.csv) 保存清理前精確候選 780 個一般檔案、568,322,476 bytes（約 541.99 MiB）。`root_results/` 表示主專案的本機 results；`external_qa/` 表示同專案獨立 QA 資料根，其中 checkout 是 linked worktree，兄弟 results 在該 worktree 外。兩者僅供辨認原件，不是 clone 可取得的公開目錄。

CSV 維持清理前歷史狀態 `proposed-not-deleted`，不改寫原提案；共有 780 筆候選，加標頭共 781 行。此狀態不是目前檔案存在或未清理的聲明，實際結果以下方完成紀錄為準。SHA256 是清理前盤點值及刪前重核值，不冒稱原測試執行前後雜湊。CSV 自身 SHA256：`715be0d33e56361db4219b236a635a0c574a49713ed7cf9a62588ed02481f1d1`。

| 候選群組（只限 CSV 所列檔案） | 檔案數 | 邏輯 bytes | 來源識別 |
| --- | ---: | ---: | --- |
| `external_qa/results/INTEGRATE-QA/build-normal` | 60 | 36,336,545 | e9322e66948331ee8d794e588927c08adea5169c |
| `external_qa/results/INTEGRATE-QA/build-sanitizers` | 60 | 52,888,531 | e9322e66948331ee8d794e588927c08adea5169c |
| `root_results/flash-acceptance-20261208/qa3/build-normal` | 60 | 36,637,169 | 1a59f3aad5d787b048f69ca83eb23da50d9a9186 |
| `root_results/flash-acceptance-20261208/qa3/build-sanitizers` | 60 | 53,303,578 | 1a59f3aad5d787b048f69ca83eb23da50d9a9186 |
| `root_results/followup-01-qa3-r3-20261202/build-normal` | 60 | 36,554,581 | 62a65f9552ffc724185cd8a3330dc6f742512834 + retained source.patch and source snapshot |
| `root_results/followup-01-qa3-r3-20261202/build-sanitizer` | 60 | 53,206,650 | 62a65f9552ffc724185cd8a3330dc6f742512834 + retained source.patch and source snapshot |
| `root_results/offline-acceptance-candidate-20261208/qa3/build-normal` | 60 | 36,659,301 | 8af7bef9c5ab8f120c799ed870d8a047d09e96ea |
| `root_results/qa-diag-06-20261202/build-77e1833b-asan-ubsan` | 60 | 51,443,781 | 77e1833b3c39daa048b018deaf7b14bcd2ad9f42 |
| `root_results/qa-diag-06-20261202/build-77e1833b-normal` | 60 | 35,340,501 | 77e1833b3c39daa048b018deaf7b14bcd2ad9f42 |
| `root_results/qa-recovery-20261202/build-4bcc9a98-asan-ubsan` | 60 | 52,234,785 | 4bcc9a98e5ac821ff3c13d59b1ecd87758a2aedd |
| `root_results/qa-recovery-20261202/build-4bcc9a98-normal` | 60 | 35,904,060 | 4bcc9a98e5ac821ff3c13d59b1ecd87758a2aedd |
| `root_results/qa-recovery-20261202/build-5e47f643-asan-ubsan` | 60 | 52,041,997 | 5e47f643bad20b1d021043274d5693eb8793794c |
| `root_results/qa-recovery-20261202/build-5e47f643-normal-rerun` | 60 | 35,770,997 | 5e47f643bad20b1d021043274d5693eb8793794c |

root 的 11 組與 external INTEGRATE 的兩組，對應原存檔的 test.sh 命令、來源、退出碼和輸出。FOLLOWUP-R3 是 `62a65f9` 加當時未提交 patch 與固定快照，並非單一 commit。`5e47f643` 首次 normal wrapper 缺退出碼，該 build 未列首批；所列是明確 exit 0 的 rerun 與 sanitizer。外部 INTEGRATE 的 target／observed source 同為 `e9322e6`，normal、sanitizer 及 docs 存檔退出碼均為 0。獨立 resource probe 不列本批，量測執行檔及其符號保留。

刪除 `.dSYM` 會失去與既有 binary UUID 配對的精確符號化能力。本輪核對所列 13 組 suite 的存檔：11 組 root stderr 為空，2 組 external INTEGRATE combined logs 未找到 sanitizer／crash／stack trace 訊號，存檔退出碼均為 0。此核對只涵蓋這批已存輸出；清理前仍須確認沒有其他待分析的堆疊或符號化用途。重建不保證相同 UUID 或位元組。來源或符號用途未明時先保留。清單保留各組來源識別（含 `5e47f643`、`4bcc9a98`、`77e1833b`、`e9322e6` 及 base-plus-patch），不承諾所有舊版來源均可由遠端持久取得；若日後需要精確重建能力，仍須另保存對應來源及工具鏈。只要 commit 未由遠端持久 ref 保護，或來源含未提交差異，就不能把公開 SHA 當成完整來源備份。

## 保留例外及後續

- 所有 resource probe 執行檔及對應 `.dSYM` 先保留，包含 120 秒 off、30 分鐘 on、外部獨立量測、候選短測與失敗／重試輪次。
- 在本次候選建置檔清理階段，所有原始命令／stdout／stderr／exit／環境／CSV／log／來源快照／patch／tar／備份／分析、實機凍結 App／CLI 及 MCU 候選資料仍保留。非 main 歷史原件的後續處置另案記錄，不能由本清單推定。沒有重新公開原始 log、binary 或第三方 firmware。
- 外部 FOLLOWUP 的當次來源與命令紀錄不足，不能用 checkout 現在的 `635c697` 代替其測試來源；其產物暫不列首批。
- 來源 refs `e67b78a`、`635c697`、`1a59f3a`、`22cc551` 保留；clean source checkout 是否移除另依 worktree 規範處理，不連帶清除父層實驗目錄。未提交 patch／來源封存另列 source 處置，不把 checkout 永久留存當成原件保全的唯一方式。截至本次盤點 PR15 尚未合併；12/8 長跑、Flash 與整合候選的實驗證據仍屬未合併候選系列。整合內容也不等於保存每個歷史 commit／未提交快照。

## 已完成的另一批純物件清理

PM／QA1 同日另有既定授權：清除了主專案 35 個純 `.o` 目錄、413 個物件、218,799,032 bytes。本頁候選不再重列這些檔案，亦不將它們計入未來回收量。該批沒有移除混合 build、binary、raw evidence、外部 QA 或 source worktree。PM 隨後另清外部 QA 五個純 `.o` 目錄、60 個物件、32,986,376 bytes；已核對本機執行紀錄。兩批合計 251,785,408 bytes，本頁候選不含這些已刪物件。此處引用本機執行紀錄，並非本頁候選的執行結果。

## 已採用的執行順序

依使用者本輪授權，先審核並發布這份去識別紀錄與精確清單，確認來源識別、原存檔及精確清單可追溯後，再清理所列例行 binary／dSYM；不需另求相同範圍授權。刪前重算 hash、檢查檔案類型與占用；有新增／更動就跳過。只處理 CSV 精確列出的檔案與已確認純符號 bundle，不移除父層 tests／build／results，也不用 git clean 或強制移除工作樹。完成後新增實際結果與保留 probe 的校驗紀錄。本輪授權不自動涵蓋 raw 原件、probe、實機凍結檔或工作樹移除。

## 780 檔實際清理結果

依本機執行紀錄，兩批都使用上述已公開 CSV 及其 SHA256，刪前逐檔核對路徑範圍、一般檔案、大小、SHA256、symlink／hard link 與占用，完成後確認列入範圍的檔案均不存在。

| 範圍 | 已刪檔案 | 邏輯 bytes | 跳過 | 刪後仍存在 |
| --- | ---: | ---: | ---: | ---: |
| `root_results/`（11 組） | 660 | 479,097,400 | 0 | 0 |
| `external_qa/`（INTEGRATE 兩組） | 120 | 89,225,076 | 0 | 0 |
| 合計 | 780 | 568,322,476 | 0 | 0 |

root 批於 2026-12-09 03:15:44–03:16:58（UTC+8）執行，刪除／刪後驗證錯誤 0；移除 990 個已空的 dSYM 內部目錄，11 個 build 與 11 個 tests 父目錄仍在。external 批同日完成，另移除 30 個已空的 dSYM bundle。兩批合計移除 195 個一般測試執行檔與 585 個配套符號檔；同層原始測試證據、probe、來源、父層 tests／build 及清單外檔案不在刪除範圍。

以上數字來自本機 root／external 分批執行紀錄的去識別摘要；原始執行紀錄仍留本機，未直接上傳。先前純 `.o` 兩批的 251,785,408 bytes 另外計算；四批合計清除邏輯大小 820,107,884 bytes。邏輯大小不等同 APFS 快照、clone、壓縮等因素影響後的實際可用空間增量。

本次只補記實際結果，沒有再次刪檔、操作硬體、修改 PR15 或合併任何 PR；raw CSV／log 的發布與後續處置仍待另案決定。公開摘要及候選檔案雜湊不能重建已刪 binary／dSYM，也不能取代原始量測資料。


## 第二批例行建置檔清理前紀錄

第二批精確清單為 [SECOND_BUILD_ARTIFACTS_SHA256.csv](SECOND_BUILD_ARTIFACTS_SHA256.csv)，992 個檔案、685,048,930 邏輯 bytes，涵蓋 248 個一般測試執行檔與 744 個配套 dSYM 成員。CSV 使用 LF，自身 SHA256 為 `e543d905061b740c5738516eabe977158f09a101045d2f4ee6011f0530a84dd7`。CSV 保留清理前候選紀錄；現況與執行紀錄界線見下方事後核對。

使用第一批相同路徑映射：`root_results/` 對應主專案 results；`external_qa/` 對應外部 QA 資料根。外部 FOLLOWUP 實際位於 `external_qa/checkout/results/FOLLOWUP-01-QA-20261202/`，不能省略 checkout。

候選分布於 root 18 個 routine 群組及外部 FOLLOWUP 兩組。既有殘餘盤點標示 root 26 組，但明列路徑實為 25 組：18 routine 加 7 probe；本清單按實際檔案計數。root 七個 probe 與其符號、外部另一個獨立量測 probe 均排除。曾被整體盤點誤分類成 routine 的 14 個 `.cpp` 是來源快照，沒有列入本清單。

每列保留清理前盤點的檔案 hash、大小、類型、來源可證性與已知異常。未知來源明列 unknown，不能拿當前 checkout SHA 代替歷史來源，也不承諾精確重建。`first_batch_sha_match` 只表示與第一批某檔逐位元一致，不是來源證明。

已知限制包括 `5e47f643` 首次 normal 缺退出碼、早期 FOLLOWUP timeout、下一輪編譯失敗，以及外部 FOLLOWUP 當次 source／command 不明；不將失敗或缺口改寫成成功。原始輸出與手改來源不在本清單。刪除 dSYM 會失去原 UUID 的精確符號化能力；未知來源／工具鏈也可能使原執行檔無法重建。

本輪原有授權涵蓋此類普通建置檔：精確紀錄公開並核對後，可逐檔重核路徑、類型、hash、連結與占用再清理，變更項目跳過。不能刪父層 build／tests 或整個群組，raw、source、probe 及工作樹均不在本批。完成後另追加實際結果。

## 第二批完成狀態：恢復後核對

清理前精確清單已隨 PR16 在 `fe210d92f2518724e73180b0e48033feb4f5445c` 公開。2026-12-09 恢復後的獨立唯讀稽核逐列核對該清單，992 項全部不在原列路徑，沒有仍存候選或核對錯誤：

| 範圍 | 清單檔數 | 清單邏輯 bytes | 原路徑不存在 | 仍存在／核對錯誤 | 紀錄性質 |
| --- | ---: | ---: | ---: | ---: | --- |
| root | 872 | 595,435,103 | 872 | 0／0 | 事後路徑現況核對；未取得原逐檔執行紀錄 |
| external FOLLOWUP | 120 | 89,613,827 | 120 | 0／0 | 另有分批清理紀錄，記載刪除 120 項、未跳過；事後核對亦相符 |
| 合計 | 992 | 685,048,930 | 992 | 0／0 | 不把事後核對當成完整執行日誌 |

root 的清理者、執行方式、時間及執行時跳過數無法由缺席路徑推定，這些欄位不補寫成「0」或成功日誌。恢復稽核當時 root 空 dSYM 目錄為 0；兩份 raw 樣本與兩個保留 probe 的大小／hash 符合既有紀錄。這只是抽樣，不證明清單外全部原件完整，也不是再次執行清理。

第一批及純物件的既有紀錄另計；加上本批原路徑已不存在的候選，歷次清單邏輯大小合計 1,505,156,814 bytes。這不是精確可用磁碟增量，也不補足 root 原執行紀錄缺口。本次文件更新沒有再次刪檔、操作硬體或合併 PR15／PR16。

## raw／source 的下一步

另見 [群組摘要與處置方案](RAW_SOURCE_GROUP_PLAN_zh-TW.md) 及 [群組快照 metadata](RAW_GROUP_SNAPSHOT.csv)。它們只公開群組層級資訊，不含原始逐檔 manifest 或 raw payload。目前預設先公開去識別摘要、來源與群組 hash 及不可重算界線，再處理本機舊非 main 原件，不公開原始 CSV／log；若使用者改選 raw 副本也上傳，再調整方案。混合快照 hash 不代表第二批清理後的 raw-only 集合；精確集合與公開紀錄落地前不刪 raw，source、probe 與未知原件分開處理。

首批 raw-only 已另固定為 [30 分鐘 fake 長跑集合](RAW_LONGRUN_SET_zh-TW.md)，公開來源、結果、限制及精確私有清單 digest；QA1 已清理該精確集合 5 檔、49,743,913 邏輯 bytes，5/5 原路徑不存在；原 manifest／CSV 保留歷史快照，摘要不能重算已刪 raw。
