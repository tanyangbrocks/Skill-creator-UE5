# Claude／UE接入契約

先讀現行repo輸入、Widget、換頁與載入流程，再將本包放入收件匣。沒有取得工程C++／Blueprint現況，不自行改存檔、創角功能或世界生成資料。此包是PNG＋可執行參考，不是uasset／已編譯外掛。

## 情境對應
| 情境 | 版本 | 目的畫面 |
|---|---|---|
| 進入世界、世界創建完成後首次進入 | creator | 真正遊戲世界首個穩定畫面 |
| 人物存好後進世界列表 | standard | 既有世界列表，不新增文案或功能 |
| 打開T | standard | 原本T面板；其正式Style A背景是頁面內容，不由轉場永久留下 |
| 關閉T | standard | 先雲合遮幕再揭世界，不倒播手或整段 |
| 世界仍在生成 | 同一套共用hold | 由真實生成進度決定ready，不編造百分比 |

## 載入與切換
1. begin成功取得事件id後暫停重複頁面操作，保留游標移動。覆層視覺Widget設HitTestInvisible；輸入鎖由既有輸入管理員處理，不靠全螢幕按鈕吞全部事件。
2. 到covered事件後（普通350ms／低動態120ms），整合端才在遮幕下交換畫面。成功掛入目的畫面後commit；同事件只一次。
3. 真正遊戲場景及UI首幀穩定後ready。先到ready、尚未commit也不能揭幕。播放過程所有非同步回呼核對event.id，舊請求的完成通知應忽略。
4. Controller每幀以單調時鐘update，不要求剛好tick到門檻。drain事件並按id消費。finished解除鎖並移除覆層；可保留池中的貼圖和Widget重用。
5. 載入失敗在揭幕前保持封閉，沿既有錯誤UI給重試或返回；retry重新等ready。若返回原頁，先確定原頁已恢復，再於hold回報rollbackReady。該呼叫只控制視覺，不回滾存檔或世界資料。揭幕已開始的錯誤不倒退遮幕，由目的頁處理。

可依此虛擬碼接入：
```js
if (controller.begin(now, variant, reducedMotion)) {
  const id = controller.event.id;
  lockPageActions(id);
  // on 'covered': mount destination behind the overlay, then:
  if (controller.event?.id === id) controller.commit(now);
  // when resources AND first visible frame are ready:
  if (controller.event?.id === id) controller.ready(now);
  // on 'finished' for this id: unlock + remove overlay
}
```
這是事件關係示例，不是直接可貼的UE程式。begin時不能立刻執行上例註解中的commit，須真正等covered回呼。

## 畫布、DPI與寬高比
覆層覆蓋遊戲Viewport，不套安全區內距，不依T面板自身小Canvas縮放。Geometry轉換與DPI只做一次。所有W/H公式取覆層局部尺寸，實體px由同一個DPI路徑換算。正常世界畫面本身不跟膜一起被壓縮。

底膜T03採Cover保比例，超寬／較方畫面裁切周邊；中央暗區保留。雲與手均等比；雲尺寸max(1.3H,.75W)、手尺寸見ANIMATION，不能各自拉滿螢幕造成胖指。T12網格按全頁UV映射，這是可變曲面場，不是寫實物件，允許隨畫布寬高重新成形。

至少驗16:9、21:9、4:3、DPI1/1.25/1.5/2。已有離線比例檢查，不等於引擎DPI通過。任一比例必須在covered時整頁不透底，揭幕完上下左右均無細邊殘留。螢幕旋轉／Resize時即時重算W/H，不以舊解析度鎖手接點。

## 圖層與材質
後到前：新／舊頁面 → 轉場的底色、T03膜 → 雲 → 殘雲 → T13/14收筆 → T12網格 → 幾何與星點 → 揭幕遮罩後的膜 → 邊緣亮線 → T07暈 → T06核 → 神手 → T11接觸光。這是renderer.js的實際次序。幕後畫面在covered點交換，不能畫一張原概念圖來假裝底膜。

正常Alpha混合是基準，RGBA檔作Straight Alpha來源；彩色PNG以sRGB解讀，Alpha為線性覆蓋。Clamp、雙線性；固定UI優先不產mip，實際依專案驗邊。整組不用Additive，否則深靛遮幕會透底。無九宮格、無Repeat，這批也沒有宣稱無縫平鋪。

T03刻意完全不透明，負責遮幕；其他PNG透明。示範masks/是灰階資料，sRGB關閉、無有損壓縮，R=膜覆蓋，0洞／1膜，Alpha固定1。實際使用動態程序，不把4張示例插幀當動畫。

把膜、雲、網格、收筆、幾何先合成一個可採樣的離屏層，再套GrandFilmUV／Coverage，最後另外畫光縫與手；或在現行渲染架構中用等價的UV／遮罩流程。shaders/GrandReveal.ush僅提供HLSL數學，不建立RT或材質節點。UI材質若不能直接多層合成，先採Retainer／RT或自訂繪製路徑並核對色彩、更新率與DPI，不能宣稱把.ush拖進去就完成。

若先用Canvas式逐行壓縮作原型，要記錄和連續shader的差異。手的接點與膜口必須共用同一halfWidth函數及pull值，不分別手調曲線；否則會手膜分離。shader邊緣AA與Canvas條帶有小差異，不要求像素相等。

## 等待資訊與失焦
本包沒有把文字烘焙到PNG。若現行載入流程已有狀態／進度，放在hold中央偏下約x.30W、y.70H、w.40W、h.10H的保留區，以專案已採用思源宋體/Noto Serif TC呈現；字型檔不隨包附。資訊屬專案資料，不自行新增假進度。R前淡去，避免遮光縫／神手。預覽的操作列與狀態字在Canvas外，只是檢查工具，不是正式UI版式。

使用應用單調時鐘；視窗失焦／暫停後可以直接跳到對應姿態，但不能跳過commit/ready。若場景切換導致Tick暫停，轉場覆層需由存活的UI／載入機制維持；不可把它綁在即將銷毀的Level Actor。使用者可取消時，沿原流程確認資料狀態後處理，不因美術封鎖取消。

## 效能與限制
同時最多一個轉場，不疊多套。池化貼圖、Widget與RT，避免每幀CPU讀回畫面；本包Node／Canvas是參考實作，UE應使用GPU或現有UI渲染路徑。沒有實機耗時保證，須記錄平台、解析度、DPI、GPU和幀耗。

若等價功能不足，先列出具體差異、保留目標，不把手改成另一種握姿、不刪光縫、不讓載入中露底，也不把分層版本偷換為一段固定長度影片。影片只能作對照或明確批准的備案，無法自行處理任意載入等待。
