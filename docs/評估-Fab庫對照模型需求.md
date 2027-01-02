# 評估：Fab 庫對照專案的模型需求

日期：2027-01-02。資料：Fab 庫快照（358 筆，其中 3D 模型 188），需求來自 `docs/plan-模型補齊.md`、`docs/設定-生物模型對照.md`。
**只憑標題與類型判斷，沒打開過內容**；以下都是「候選」，風格、面數、骨架、授權細節要裝進測試專案後才能確認。

## 先講三個限制
1. **風格**：專案的世界是體素方塊，目前生物與物品都是單色低面數佔位。庫裡有大量寫實素材（Megascans、Megaplants、Paragon），放進方塊世界會不協調；低多邊形（Low Poly）與 Stylized 系列較可能合。風格要你決定。
2. **生物骨架**：`docs/設定-生物模型對照.md` 規定生物要依「部位表」（頭、軀幹、左右臂、左右腿，骨頭名＝部位 Id）。庫裡的角色（Paragon、MetaHuman 衣物、各種 Rigged 角色）骨架各不相同，要用的話得做重定向或只取靜態網格，工作量要另評。
3. **登記**：任何素材進專案都要走 `docs/plan-asset-registry.md`（查表載入），並登記來源、作者、授權到素材記錄表；庫裡項目授權多為 Fab Standard（personal），可商用但不可轉售原始素材。

## 依專案需求分類的候選

- **武器與工具**（補 `WeaponWoodSword` 等）：Free Fantasy Weapon Sample Pack、Free Melee Weapon Pack (PBR and Stylized)、Stylized Newbie Weapons Pack、Weapons FREE - Low Poly、Funny Weapons Free、Sword。
- **缺的 17 個物品**（熔爐、鐵砧、鐵桶、火把、燧石、玻璃、木炭、銅錠…）：Medieval Banquet、FANTASTIC - Village Pack、Fantasy FREE - Low Poly、Stylized Library、Garage Tools、Construction Site VOL. 1／2、Misc Props - UB Free Pack、Free Stylized Lava Rock。火把、鐵砧這類不一定有，要裝後對名稱。
- **生物（NPC／魔獸／白獸）**：Animals FREE - Low Poly、Animals - Low Poly Animated Pack、Monster、Free clown monster、Vampire、Sakura Dragon、Knight 2、Cartoon Yellow Canary、Eurasian Robin、Inferno World Free - Low Poly；人形可看 Creative Characters FREE、Free Medieval Assassin Girl、Chinese Ancient Guard。Paragon 系列（Wraith、Wukong、Morigesh、Shinbi、Countess、Sevarog、Greystone、Gideon、Kwang、Sparrow、Minions）是完整寫實角色，適合當敵人／Boss 候選，但風格與骨架見上面限制。
- **生物群系元件（植物、岩石）**：Stylized Nature Pack、Low Poly Nature: Essentials、Trees and bush Pack LOWPOLY、FREE Stylized Foliage、FREE Stylized Forest Sample、Cozy Nature – Foliage Pack、Free Pack - Rocks Stylized、Rock Environment Pack、Free Birch Biome Sample；寫實系：Megaplants 約 40 個、European Beech、Free Mega Tree。
- **結構／城鎮**（體素模板之外的可放置物件與裝飾）：FANTASTIC - Village Pack、Bazaar、Modular Rural Cabins、Old Mine、Soul: Cave、Soul: City、Saloon Interior；ElderBoom Hollow 是整個專案（只能取 FBX／GLB 網格）。
- **不可裝**：Goddess Temple、Military Trench、Dark Ruins、Medieval Village、Derelict Corridor 等 Megascans Sample（整個專案）、Dead Tree（Fab 暫無下載）、Nordic Forest Cluster、Forest Terrain、High Tech Base。

## 建議
先決定風格（偏低多邊形還是寫實），再對照「缺的 17 個物品」與「生物」兩塊挑 1～2 個包進測試專案試裝，確認骨架與尺度再擴大。特效那份見 `docs/評估-Fab庫對照特效素材表.md`。
