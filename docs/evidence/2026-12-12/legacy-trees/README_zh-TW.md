# 七版歷史測試來源樹重建

> 下文保留當時的盤點與保存狀態。後續處置見[清理完成紀錄](../REMAINING_CLEANUP_zh-TW.md)。

[對映表](trees.csv)記錄四個本機分支端點及三個中間版本的完整原 commit ID、直接父提交、根 tree ID、遞迴檔案數（含符號連結）與重建順序。盤點基準為主線 `a17321b970f4062b390116bcc90f48b7007b968e`。七個原提交都未合入該版本的提交歷史。

## 如何組回內容

| 代號 | 原分支或中間版本 | 來源與操作 |
| --- | --- | --- |
| early | dev/diag-resource-probe-20261202 | 從 `62a65f9` 開始，套用下述四檔及狀態列 |
| integrate | dev/diag-resource-integrate-20261202 | 從 `66d2a24` 開始，套用相同四檔及狀態列，保留此基底的其他改動 |
| flash | dev/flash-offline-acceptance-20261208 | 從 `5167f73` 開始，只取整合版的 `msu2_macos_app/tests/test_flash.cpp` |
| long | dev/resource-longrun-20261208 | 從 `5167f73` 開始，只取整合版的探針文件、腳本與 C++ 測試 |
| level | `fef2e2d` | 由 long 套用 [第一份反向差異](to-level.patch.txt) |
| disconnect | `9936437` | 由 level 套用 [第二份反向差異](to-disconnect.patch.txt) |
| duration | `adc620e` | 由 disconnect 套用 [第三份反向差異](to-duration.patch.txt) |

早期兩版各從自己的父提交取出檔案，依 [source-02 對映](../../2026-12-10/legacy-artifacts/SOURCE_OVERLAY_FILES.csv)覆入四檔，再以[共用的歷史原文](status-06.txt)替換當時 STATUS 表格的第 06 列。該列所述本機摘要留存是當時的紀錄。兩份 STATUS 的其他內容不同，不能互換整檔。

整合版為 `8af7bef9c5ab8f120c799ed870d8a047d09e96ea`，父提交為 `5167f73`。探針三檔分別是 `docs/RESOURCE_PROBE_zh-TW.md`、`msu2_macos_app/scripts/resource_probe.sh` 與 `msu2_macos_app/tests/controller_resource_probe.cpp`。early 與 integrate 的探針腳本模式為 100755，long 與三個中間版本則是 100644，重建時保留各自的 Git 模式。最後三步按表格順序反向套用零行上下文差異，每一步先比對完整 tree 才繼續。

## 從 GitHub 獨立驗證

使用 Git、Python 3.9 以上與空的目的目錄。將下列兩個參數換成已發布且包含本目錄的分支名與固定 40 位提交 SHA。不要使用淺層 clone、共用物件庫或只有檔案的 ZIP。

```sh
set -eu
branch='<已發布的分支>'
revision='<該分支已核對的完整提交 SHA>'
git clone --single-branch --branch "$branch" https://github.com/xdxd-lab/msu2-mini-studio.git legacy-check
cd legacy-check
git checkout --detach "$revision"
test "$(git rev-parse HEAD)" = "$revision"
python3 -B docs/evidence/2026-12-12/legacy-trees/verify_trees.py
```

[驗證腳本](verify_trees.py)在臨時 bare repository 內使用獨立 index 與物件庫，從 clone 讀取已公開基底，不需原本機分支。它只處理 Git 資料，不執行歷史測試或裝置程式。預期輸出七行 PASS，依序為 290、290、289、292、292、292、292 項，退出碼為 0。每版根 tree 必須與表中相符，涵蓋路徑、檔案內容、Git 模式與連結目標。臨時物件於退出時移除。發布前在主線 clone 加入候選資料的演練不能代替發布後的固定版本取回驗證。

## 證據界線

- 原 commit ID 僅供追溯。這份資料不保存原作者、提交者、時間、訊息或簽章，無法單靠它重建相同 commit 物件、分支歷史或 reflog。若需要原提交身分，仍須保有原 Git 物件及可達參照。
- [12/2 探針來源](../../2026-12-10/legacy-artifacts/README.md)包含未提交版本。四檔相同不足以把 120 秒結果歸給 early 或 integrate 整樹。外部 QA 的 detached HEAD 也不能證明其所有測試的來源。
- [12/8 驗證摘要](../../2026-12-08/README.md)的假 Flash 一般與 sanitizer 測試歸屬 flash，30 分鐘診斷假傳輸歸屬 long。整合版與中間版均不因此取得相同測試結果。原始輸出有缺口，已清理的量測不能從 tree 或摘要重算。
- 這份紀錄未執行實機驗收，也未刪除分支、工作樹或外部 QA 原件。
