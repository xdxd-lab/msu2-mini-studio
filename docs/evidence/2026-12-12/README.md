# C批兩份來源封存清理完成

另見[外部 QA 重複檔案盤點](EXTERNAL_QA_DUPLICATES_zh-TW.md)。當時列出的 50 個候選已清理，詳見[後續完成紀錄](REMAINING_CLEANUP_zh-TW.md)。

同日另見[已交付 checkout 與本機 refs 完成紀錄](LOCAL_CHECKOUT_CLEANUP_zh-TW.md)，以及[r3 patch／helper 歷史實際內容保存](remaining-sources/README_zh-TW.md)。後者的本機原件已另批清理，與本頁兩 tar 已清狀態分開。

2026-12-12。使用者具體授權後，依固定私有兩檔manifest處置source-01、source-02原tar，各6,275,584 bytes，合計2檔、12,551,168邏輯bytes。此為選定檔案大小，不代表APFS實際釋放量。候選CSV與原hash是歷史快照，不能據此認定兩tar目前仍存在。

私有TWO_SOURCE_TARS.csv digest：`f3e0f97e0a1a03b8560af0213b34e9164362a512cdaa054b9628167bf5baf598`。source-01原SHA256 `f67429f2439634dfd0b466bcadad354292507bc2483f0ed3a718a86ec5d56cf3`；source-02原SHA256 `5df6e9794c6b16d5848d297659dab371ffb1b1d52b59622c9670949e2e8dd02e`。私有逐檔路徑及含本機資訊的原始journal不公開。

執行前兩檔均為一般檔、0644、nlink=1，size/hash符合固定manifest，lsof未見占用；原fail-closed runner逐檔在unlink前重核，保留耐久intent與刪後audit。程序exit0，stdout為EXECUTION_AND_POST_AUDIT_PASS，兩路徑缺席；退出碼由當次執行工具回覆保存。獨立QA事後核驗PASS：固定兩路徑均缺席；原日誌prefix未變，新增2筆intent、2筆unlinked、2筆逐項post-audit及最終post-audit/run-complete；父目錄inode與相鄰直接項快照一致，helper hash符合原基準。

固定歷史1007fa24的遠端來源已由先前QA1實取並各重建289來源payload/mode及內部symlink通過。本輪僅重取1007的DRAFT_FILES.csv並核digest `16a901aad4d2280e0af7ac2555ffa22fde4e5e72bdd382adb824e9199bb21585`，未重跑289重建或產品測試。來源payload不能還原原tar位元、headers/排列、mtime、xattr/resource fork及AppleDouble sidecars；也不承諾原binary/UUID/工具鏈或量測重現。兩tar原封存能力已隨清理失去。

本次只處置兩tar，父目錄保留；相鄰直接項核對不等於遞迴驗證所有內容。名稱檢查與unlink之間仍有POSIX競態限制；本輪未見核對差異。helper、MCU/韌體、其他source、圖片及refs均未納入。A/B與先前raw/build另依各自完成紀錄，不重計入本次。原始私有紀錄與hash不能由公開摘要重建。

來源與損失的歷史詳情見[12/11來源封存補記](../2026-12-11/README.md)。本頁不包含原始私有journal。
