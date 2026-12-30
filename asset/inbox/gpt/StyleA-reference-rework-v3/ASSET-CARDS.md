# 逐件元件卡

來源/座標/方法以layout.json為準，材質及層次見SPEC。全部裝飾不命中、不含文字。

## A18_ruyi_tab_upper_v3

- 檔案：assets/A18_ruyi_tab_upper_v3.png
- 尺寸：[128, 72]
- 來源：A15
- 方法：source RGB and warm ridge alpha isolation; uniform resample; no freehand contour redesign
- 原生配置：[566.5862068965517, 4.517241379310344, 72.82758620689656, 40.96551724137931]
- 差異：native reference is only30px high; alpha separation and resampling remain approximate; low-alpha glow is recovered not original layer
- 規則：等比，不九宮格、不Repeat；具體局部見SPEC；UE待驗。

## A19_ruyi_tab_lower_v3

- 檔案：assets/A19_ruyi_tab_lower_v3.png
- 尺寸：[128, 72]
- 來源：A15
- 方法：source RGB and warm ridge alpha isolation; uniform resample; no freehand contour redesign
- 原生配置：[566.5862068965517, 53.51724137931034, 72.82758620689656, 40.96551724137931]
- 差異：native reference is only30px high; alpha separation and resampling remain approximate; low-alpha glow is recovered not original layer
- 規則：等比，不九宮格、不Repeat；具體局部見SPEC；UE待驗。

## A20_button_finish_v3

- 檔案：assets/A20_button_finish_v3.png
- 尺寸：[128, 40]
- 來源：A15
- 方法：source RGB and warm ridge alpha isolation; uniform resample; no freehand contour redesign
- 原生配置：[1285.857142857143, 50.642857142857146, 114.28571428571428, 35.71428571428571]
- 差異：native reference is only30px high; alpha separation and resampling remain approximate; low-alpha glow is recovered not original layer
- 規則：等比，不九宮格、不Repeat；具體局部見SPEC；UE待驗。

## A21_outer_corner_v3

- 檔案：assets/A21_outer_corner_v3.png
- 尺寸：[128, 72]
- 來源：A15
- 方法：source RGB and warm ridge alpha isolation; uniform resample; no freehand contour redesign
- 原生配置：[1514.7413793103449, 3.4482758620689635, 69.51724137931035, 39.10344827586207]
- 差異：native reference is only30px high; alpha separation and resampling remain approximate; low-alpha glow is recovered not original layer
- 規則：等比，不九宮格、不Repeat；具體局部見SPEC；UE待驗。

## A09_orb_ring_v3

- 檔案：assets/A09_orb_ring_v3.png
- 尺寸：[600, 600]
- 來源：A15#27
- 方法：reference-guided explicit technical line reconstruction; not native imagegen
- 原生配置：球600共同畫布
- 差異：工程近似；未承諾逐像素一致
- 規則：等比，不九宮格、不Repeat；具體局部見SPEC；UE待驗。

## A10_purple_flow_v3

- 檔案：assets/A10_purple_flow_v3.png
- 尺寸：[600, 600]
- 來源：A15#28
- 方法：original A15 RGB + two sparse band masks + estimated chromatic alpha; source crop[13,350,310,310] resized600
- 原生配置：球600共同畫布
- 差異：source-mapped two band regions; alpha and band envelope estimated; preserves fine original lines inside the bands
- 規則：等比，不九宮格、不Repeat；具體局部見SPEC；UE待驗。

## orb_grid_600_v3

- 檔案：assets/orb_grid_600_v3.png
- 尺寸：[600, 600]
- 來源：A15#28
- 方法：reference-guided tilted spherical projection, front-z>=0, not rectangular grid
- 原生配置：球600共同畫布
- 差異：工程近似；未承諾逐像素一致
- 規則：等比，不九宮格、不Repeat；具體局部見SPEC；UE待驗。

## orb_stars_600_v3

- 檔案：assets/orb_stars_600_v3.png
- 尺寸：[600, 600]
- 來源：A15#31
- 方法：reference-guided explicit technical line reconstruction; not native imagegen
- 原生配置：球600共同畫布
- 差異：工程近似；未承諾逐像素一致
- 規則：等比，不九宮格、不Repeat；具體局部見SPEC；UE待驗。

## A15_ellipsoid_membrane_v3

- 檔案：assets/A15_ellipsoid_membrane_v3.png
- 尺寸：[1400, 800]
- 來源：A15#32
- 方法：reference-guided explicit technical line reconstruction; not native imagegen
- 原生配置：[195, 114, 1400, 800]
- 差異：工程近似；未承諾逐像素一致
- 規則：等比，不九宮格、不Repeat；具體局部見SPEC；UE待驗。

## A15_ellipsoid_grid_v3

- 檔案：assets/A15_ellipsoid_grid_v3.png
- 尺寸：[1400, 800]
- 來源：A15#32
- 方法：reference-guided explicit technical line reconstruction; not native imagegen
- 原生配置：[195, 114, 1400, 800]
- 差異：工程近似；未承諾逐像素一致
- 規則：等比，不九宮格、不Repeat；具體局部見SPEC；UE待驗。

## A15_ellipsoid_contour_v3

- 檔案：assets/A15_ellipsoid_contour_v3.png
- 尺寸：[1400, 800]
- 來源：A15#32
- 方法：reference-guided explicit technical line reconstruction; not native imagegen
- 原生配置：[195, 114, 1400, 800]
- 差異：工程近似；未承諾逐像素一致
- 規則：等比，不九宮格、不Repeat；具體局部見SPEC；UE待驗。

## A14_bottom_ink

- 檔案：reuse/A14_bottom_ink.png
- 尺寸：[718, 267]
- 來源：A_14_personal-panel.png
- 方法：reference original RGB + explicit region polygon + warm-color alpha estimate; no geometric redesign
- 原生配置：[864, 724, 718, 267]
- 差異：工程近似；未承諾逐像素一致
- 規則：等比，不九宮格、不Repeat；具體局部見SPEC；UE待驗。

## A15_bottom_ink

- 檔案：reuse/A15_bottom_ink.png
- 尺寸：[718, 267]
- 來源：A_15_skill-space.png
- 方法：reference original RGB + explicit region polygon + warm-color alpha estimate; no geometric redesign
- 原生配置：[864, 724, 718, 267]
- 差異：工程近似；未承諾逐像素一致
- 規則：等比，不九宮格、不Repeat；具體局部見SPEC；UE待驗。

## A14_top_ink

- 檔案：reuse/A14_top_ink.png
- 尺寸：[652, 157]
- 來源：A_14_personal-panel.png
- 方法：reference original RGB + explicit region polygon + warm-color alpha estimate; no geometric redesign
- 原生配置：[759, -16, 652, 157]
- 差異：工程近似；未承諾逐像素一致
- 規則：等比，不九宮格、不Repeat；具體局部見SPEC；UE待驗。
