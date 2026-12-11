# 已交付 checkout 與本機 refs 整理

2026-12-12。使用者指定整理範圍後，刪前重核三個已交付文件 checkout：tracked／untracked／ignored 狀態均空、HEAD 為 main `74211a2924bc78451ec0d0ba18f8f191c44fdb5d` 祖先、lsof 未見檔案占用。分別以正常 `git worktree remove` 移除，不使用 force，三次 exit 0；父層 results、QA、交接與原始私有清單保留。

| 已移除 checkout 對應 PR | 固定 HEAD | tracked bytes | 原 du KiB |
|---|---|---:|---:|
| PR18 文件 | `641984a9f4cc7eba3032c05e8d5551aa430b226a` | 6,322,191 | 6,908 |
| PR16 文件 | `f84cdc75da97b8b99055df4349eb77f847d2ffc2` | 6,319,157 | 6,904 |
| PR17 文件 | `63f01024c9951b88a27040023a219181d5821b3c` | 6,319,242 | 6,904 |

合計 18,960,590 tracked bytes，原 du 20,716 KiB；兩者是盤點計量，不代表 APFS 實際釋放量。三個提交皆已是遠端 main 的可達歷史，移除 checkout 不刪除遠端來源。

另在保存原 SHA、核對已合入 main 且沒有 checkout 占用後，以正常 `git branch -d` 刪除四個本機 ref，每次 exit 0：PR15 候選 `dev/offline-acceptance-candidate-20261208`（`de383189ddb3056652eae041b7a4d5740987f2ff`）、PR16 的 `docs/build-cleanup-record-20261209`、PR18 的 `docs/c-tar-completion-20261212`、PR17 的 `docs/pr16-merged-status-20261212`（後三 SHA 如表）。沒有刪除遠端 refs、重寫歷史或執行 Git GC。

本批不納入非 main 祖先的 e67／635／22cc／1a59 實驗 refs、外部 QA checkout 與 ignored 備份／樣本、MCU／韌體、r3 source／patch 或 helper。其來源身份、未知資料及原件另行判斷，不能把整個含資料目錄當 cache。[r3／helper 保存內容與限制](remaining-sources/README_zh-TW.md)另列，發布與重取核對前不刪原件。這次沒有執行產品或硬體測試。
