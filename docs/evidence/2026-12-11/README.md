# 2026-12-11 來源封存處置補記（含12/12 C完成入口）

本頁補記[12/10 歷史來源保存方案](../2026-12-10/legacy-artifacts/README.md)的後續驗證結果。2026-12-11後續狀態：[A／B精確清理已完成](AB_CLEANUP_COMPLETION_zh-TW.md)，兩份原始摘要的 `mode=EXECUTING` 保持不改，完成判定與欄位限制另記；[C批兩tar已於2026-12-12清理](../2026-12-12/README.md)。下方「本次文件沒有清理」描述原來源補記的工作範圍，不表示A／B／C目前仍在。

先前保留最後兩份 tar 至遠端來源可實取並重建的條件，已於固定提交 `1007fa24a569b4aa15d988ccd202d602575efe47` 滿足。GitHub 下載的17個 manifest 成員逐檔 size／hash 通過，mode 依遠端 manifest／Git 記錄核驗；DRAFT_FILES.csv SHA256 為 `16a901aad4d2280e0af7ac2555ffa22fde4e5e72bdd382adb824e9199bb21585`。以實取 base `62a65f9552ffc724185cd8a3330dc6f742512834` 加實取 overlay，按 stored→repository mapping 及 payload mode 恢復，兩組各289個來源 path／bytes／hash／mode與內部 symlink target 均通過。source-01.patch 單獨套用產生0644的 script，須依payload恢復0755；歷史 `.md.txt` 儲存檔須按 mapping 還原原 `.md` 路徑。這次核驗只驗來源恢復，沒有重跑原120秒／1800秒測試。

固定發布來源為[1007fa2 的 legacy-artifacts](https://github.com/xdxd-lab/msu2-mini-studio/tree/1007fa24a569b4aa15d988ccd202d602575efe47/docs/evidence/2026-12-10/legacy-artifacts)，base archive 實取2,700,342 bytes、SHA256 `30088812481ee3c09de566e90bee4cc5f39a9137dd4a41248733c9af6494db12`。17個成員不含 DRAFT_FILES.csv 自身；該 digest 是1007的固定歷史快照，後續文字／manifest更新有各自新digest，不以新digest覆蓋本次遠端驗證對象。

source-01 原 tar：6,275,584 bytes，SHA256 `f67429f2439634dfd0b466bcadad354292507bc2483f0ed3a718a86ec5d56cf3`。
source-02 原 tar：6,275,584 bytes，SHA256 `5df6e9794c6b16d5848d297659dab371ffb1b1d52b59622c9670949e2e8dd02e`。
合計2檔、12,551,168邏輯bytes。私有精確兩檔清單為 UTF-8 LF CSV，欄位 relative_path,size_bytes,sha256，按相對project根的UTF-8路徑排序；digest 為 `f3e0f97e0a1a03b8560af0213b34e9164362a512cdaa054b9628167bf5baf598`；不公開私有清單路徑。

清理原tar後，公開hash或來源payload不能重建原6,275,584-byte封存位元、tar headers／成員排列。公開來源未保存或不承諾還原原mtime、xattr／resource fork及每份290個AppleDouble sidecars。公開恢復承諾僅限來源payload內容、mode及內部symlink；不承諾工具鏈、原binary／UUID或原量測重現。未發現上述封存metadata為本次來源恢復必要依賴的證據，但這不等於metadata已另備份。

下段為12/11刪除前保留條件的歷史快照；12/12實際完成狀態見頁首連結。C批的遠端來源保全前提已滿足；本次文件沒有清理A／B／C任何原件。兩tar可在本補記公開並核驗、當前逐檔檢查通過後，按精確清單分批處置；本補記不代表已刪。probe與expanded副本另有獨立預檢及完成紀錄，不從tar結果推定其清理狀態。原權利與授權界線不變。

## B批展開來源中的測試圖片副本

B批兩個展開來源集合各包含24個 `manual_test_kit/images` 來源樹測試素材，共48個一般檔、1,162,722邏輯bytes；這48檔已包括在B批616一般檔／11,022,208 bytes及三批650一般檔合計內，不能再加算。48/48逐檔與對應tar及固定GitHub base＋overlay重建樹的size／SHA／mode相同，是可恢復來源樹中的重複副本；不是其他raw／QA影像或可能實機畫面。

本次候選只涵蓋私有B精確manifest所列的這48檔，不表示所有images都可刪。其他影像、可能實機畫面、未知素材與未選集合仍排除。B前提可採保留且核驗對應tar，或已實取並核驗遠端來源重建；展開的.git等非payload metadata不在來源恢復承諾。上述B與C刪前條件是12/11歷史快照；A／B與12/12 C實際完成紀錄依頁首連結，本頁來源補記未執行清理。

## 本次完成紀錄補記的來源重核

以下是A／B完成頁定稿前的歷史核對快照，非12/12現況：另從固定1007重新取得DRAFT_FILES.csv及17個成員，17／17的size／hash通過，並從固定commit的Git tree核對17／17 mode通過。這是成員可取回性的本輪核驗；base archive及每組289-source-payload重建仍引用先前已完成的獨立QA1結果，本輪沒有重新下載base或重跑來源重建。兩tar本機當前size／hash仍與上列基準相符，C維持待授權與刪前即時預檢。

12/12 C完成入口更新後，legacy目錄當前17成員的DRAFT_FILES.csv SHA256為 `3840f3c443963ec677a5a83d8925e429b3201c1bfdadd2b3cbbf73bb067f5440`；它排除自身，只更新當前README成員的size／hash，不取代上列固定1007遠端驗證的歷史digest。A／B私有原始紀錄未改寫。
