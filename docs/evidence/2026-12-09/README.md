# 2026-12-09 離線證據與建置清理提案

本頁為清理前審查草稿，尚未推送、合併或執行下列候選清理。盤點使用假傳輸測試既有檔案，沒有執行產品、開啟硬體或新增量測。完整原始輸出、CSV、日誌、來源快照／patch、備份及既有分析留本機；摘要與雜湊不代替原件。

## Git 狀態

查核時 main 為 `5167f730961d2b78a8fab71e9e48d869621d4998`。PR15 為 open Draft，head `de383189ddb3056652eae041b7a4d5740987f2ff`；該 head 的 [CI run 48095557754](https://github.com/xdxd-lab/msu2-mini-studio/actions/runs/48095557754) 成功，含文件、語法、App／CLI、一般離線套件、ASan／UBSan 及硬體 driver 連結，driver 未執行。CI 沒有重跑本機 30 分鐘 probe，亦未實機驗證。

12/8 長跑來源仍為 `22cc551`，Flash normal／sanitizer 來源為 `1a59f3a`，整合候選直接短測來源為 `8af7bef`；不把這些歷史驗證改標成 main 或新 head。

## 清單與相對路徑

[BUILD_ARTIFACTS_SHA256.csv](BUILD_ARTIFACTS_SHA256.csv) 列出精確候選 780 個一般檔案、568,322,476 bytes（約 541.99 MiB）。`root_results/` 表示主專案的本機 results；`external_qa/` 表示同專案獨立 QA 資料根，其中 checkout 是 linked worktree，兄弟 results 在該 worktree 外。兩者僅供辨認原件，不是 clone 可取得的公開目錄。

所有 CSV 項目仍是 `proposed-not-deleted`。SHA256 為本次事後盤點及核對值，只識別目前檔案，不冒稱原測試執行前後雜湊。CSV 自身 SHA256：`715be0d33e56361db4219b236a635a0c574a49713ed7cf9a62588ed02481f1d1`。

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
- 來源 refs `e67b78a`、`635c697`、`1a59f3a`、`22cc551` 及工作樹先保留；另行核准持久來源備份或 archive refs、保全 ignored 原件並校驗後，才討論移除工作樹。截至本次盤點 PR15 尚未合併；12/8 長跑、Flash 與整合候選的實驗證據仍屬未合併候選系列。整合內容也不等於保存每個歷史 commit／未提交快照。

## 已完成的另一批純物件清理

PM／QA1 同日另有既定授權：清除了主專案 35 個純 `.o` 目錄、413 個物件、218,799,032 bytes。本頁候選不再重列這些檔案，亦不將它們計入未來回收量。該批沒有移除混合 build、binary、raw evidence、外部 QA 或 source worktree。PM 隨後另清外部 QA 五個純 `.o` 目錄、60 個物件、32,986,376 bytes；已核對本機執行紀錄。兩批合計 251,785,408 bytes，本頁候選不含這些已刪物件。此處引用本機執行紀錄，並非本頁候選的執行結果。

## 核准後順序

依使用者本輪授權，先審核並發布這份去識別紀錄與精確清單，確認來源識別、原存檔及精確清單可追溯後，再清理所列例行 binary／dSYM；不需另求相同範圍授權。刪前重算 hash、檢查檔案類型與占用；有新增／更動就跳過。只處理 CSV 精確列出的檔案與已確認純符號 bundle，不移除父層 tests／build／results，也不用 git clean 或強制移除工作樹。完成後新增實際結果與保留 probe 的校驗紀錄。本輪授權不自動涵蓋 raw 原件、probe、實機凍結檔或工作樹移除。
