# 精確公式與取樣約定

以下新增公式是本輪設計，不是原圖重建解出的唯一曲面。實作先照公式得到一致基準，再用兩張原圖與UE結果調校。參數在parameters.json。

## 模型投影與邊連線
頂點p=(x,y,z)各0～1，中心c=(.5,.5,.5)。旋轉角a=spin_deg_s*t轉rad。令dx=x-.5、dz=z-.5：
`X=.5+dx*cos(a)+dz*sin(a)`，`Y=y`，`Z=.5-dx*sin(a)+dz*cos(a)`。

這個矩陣是方向權威，從模型+Y端俯視為定義的正自轉；不要把UE的Yaw/Pitch名稱直接當同一軸。正交屏幕點=(rect.x+X*rect.w, rect.y+Y*rect.h)。對本文給定的雙錐和四面體，整圈X仍落0～1，無需每幀重新fit bounding box。不得每幀AutoFit導致縮放呼吸。t=0就是所列頂點投影，與原圖近似但不是逐像素描線。

邊(i,j)的Zmid=(Zi+Zj)/2。令q=smoothstep(.25,.75,Zmid)，線alpha=lerp(alpha_min,alpha_max,q)。因轉動導致前後透明不同屬深度表現，不是另加閃爍。面依faces三點畫，alpha=.018；所有面先後排序可依平均Z由小到大，線在面上。菱片無完整自轉，對屏幕投影繞rect中心做`A*sin(2πt/T)`的Roll。若A負代表初始往負角擺，不是負週期。

## A14波面公式
u,v∈[0,1]；橫線固定v、沿u採樣，縱線固定u、沿v採樣，包含兩端，不能將N條理解為N格。

`H=(1-u)*(1-v)*h00+u*(1-v)*h10+(1-u)*v*h01+u*v*h11 + B*sin(π*u)*sin(π*v)`。

為避免整片變成普通彎格板，先用JSON的四條三次Bezier邊界建立Coons曲帶。每條四個控制點允許超出0～1（只有頂點模型必須0～1），這是曲帶形狀控制，不能裁掉控制柄。Bezier `B(t)=(1-t)^3 P0+3(1-t)^2t P1+3(1-t)t² P2+t³P3`。
令T(u)、B(u)、L(v)、R(v)，四角P00=T(0)、P10=T(1)、P01=B(0)、P11=B(1)，則 `C=(1-v)T(u)+vB(u)+(1-u)L(v)+uR(v)-[(1-u)(1-v)P00+u(1-v)P10+(1-u)vP01+uvP11]`。
投影：`X=C.x+.12*(H-.5)`，`Y=C.y-.35*(H-.5)`。在t=0按整片表面取樣極值建立一次static bbox(Xmin,Ymin,Xmax,Ymax)，映射進元件rect，之後凍結該映射；曲面可見輪廓仍會有輕微波動，但控件布局不動。

屏幕Y再加 `A_height*rect.h*sin(2π*(t/T-u+.35*v)+phase)*sin(π*u)*sin(π*v)`，等相位前進至u增大、v減少，呈右上行進。波幅是**最大高度比例**，實際由邊界sin包絡降低。屏幕Roll微擺最後套用，pivot=rect中心，順時針為正。

邊界alpha=`smoothstep(0,.10,u)*(1-smoothstep(.88,1,u))*smoothstep(0,.08,v)*(1-smoothstep(.86,1,v))`。所列line_alpha_range最大值乘此mask；不再另乘同義的美術邊界fade兩次。

每條曲線取129點（128段），避免長直弦；交點發光只取24個。選點索引：列全部交點，排除最外圈，令row-major序號j，為避免規律每行一樣，排序鍵`hash=(j*1103515245+12345) mod 2147483648`，取鍵最小24個，固定不隨幀重抽。不是runtime隨機。

## A15橢球投影
θ、φ各[-88°,88°]。橫線固定φ均勻11條，經線固定θ均勻19條：
`X=.5+.49*sin(θ)*cos(φ)`；`Y=.5+.49*sin(φ)`；`Z=cos(θ)*cos(φ)`。
屏幕映射rect，Y再加`.002*rect.h*sin(2π*t/48-θ)*cos(φ)`，θ用rad。加±.5°Roll/96s。

線alpha `.065*(.35+.65*(1-Z))*smoothstep(0,.12,u)*(1-smoothstep(.88,1,u))`，其中u=(θ+88°)/176°；中心更低，輪廓更明確，但端點仍柔淡。面填0。交點同前固定取24個，alpha.12。這是經緯投影，不是將A14網格拉寬。

## 四側霧包絡
在整體panel rect取u,v。各側距離d：top=v、bottom=1-v、left=u、right=1-u。沿邊s：top/bottom用u，left/right用v。按depth_knots線性插值D(s)。
`env=smoothstep(0,.006,d)*(1-smoothstep(.12,1,d/D))`，d≥D令0。
`aSide=cap*env*(.65+.35*density)*drawRectSoftClip`。density∈[0,1]，圖片alpha可作density；此時不要把同一alpha既當密度又當貼圖opacity相乘兩次。

drawRectSoftClip在自身rect內到四邊的最小距離為m時取smoothstep(0,6source px,m)，外為0。與參數式包絡相乘可保證draw範圍內淡出。

中央留白：若在rect[.26,.22,.80,.69]內mask=0，外側距離用 `max(x0-u,0,u-x1,y0-v,0,v-y1)`，mask=smoothstep(0,.025,distance)。資訊框內0，外18source px恢復；A15球用mask=smoothstep(153,177,distanceTo(168,504))。最後四側a使用 `min(.22,1-∏(1-aSide))*centerMask*infoMask*orbMask`。

霧色#ADB1CF，將最終alpha正常疊在底色；不以加色混合模擬。頂／底／左／右內紋初相位建議(0,.17)/(.31,.43)/(.52,.11)/(.73,.29)，按各主軸cycle speed緩移，輪廓mask固定。

## 球內UV
centerUV=(.5,.5)，q=UV-center。角a=3°*t；UVq=R(-a)*q（取樣反向才能顯示順時針）。在旋轉前的q上加扭曲：
`warp=.004*sin(π*clamp(1-length(q)/.405,0,1)) * (sin(2πt/36+6*q.y), cos(2πt/36+6*q.x))`。
只扭曲A10，Clamp，套原資產內alpha；外安全mask沿原README242/600～248/600規則，不再套第二份206～242 fade。若初測發現邊緣變薄，可先warp=0測旋轉，不能補黑底。

亮度上限：取sRGB原RGB，m=max(R,G,B)；RGB*=min(1,(220/255)/max(m,1e-6))，再由sRGB正確轉線性合成。alpha*=.62。引擎取樣已轉線性時，應先使用等效線性上限與同比調節，不能混用220/255的線性值。
