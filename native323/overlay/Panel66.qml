import QtQuick
Item {
    id:panel
    property bool uiTW:false
    property int dialogueMeters:8
    readonly property string rangeLabel: {
        const m=dialogueMeters
        const label=m===5?(uiTW?"近距離":"近距离"):m===8?"沉浸":m===12?(uiTW?"標準":"标准"):m===20?(uiTW?"遠距離":"远距离"):(uiTW?"自訂":"自定义")
        return label+"  ·  "+m+(uiTW?" 公尺":" 米")
    }
    property bool subTW:false
    property var spectrum:[0,0,100,100,0xffffff]
    readonly property bool customRGB:tab===4 && spectrum[1]===9
    readonly property int pitch:tab===4 ? (customRGB?67:73) : 78
    readonly property string styleLabel:(uiTW?["原版波浪","A  細柱頻譜","B  峰線頻譜","C  對稱頻譜","關閉"]:["原版波浪","A  细柱频谱","B  峰线频谱","C  对称频谱","关闭"])[spectrum[0]]
    readonly property string colorLabel:(uiTW?["自動","漸變","跟隨歌詞","白色","金色","粉色","淡紫","天藍","薄荷綠","自訂"]:["自动","渐变","跟随歌词","白色","金色","粉色","淡紫","天蓝","薄荷绿","自定义"])[spectrum[1]]
    readonly property string colorHex:"#"+Number(spectrum[4]).toString(16).padStart(6,"0").toUpperCase()
    property int cardBg:60
    property int radioBg:93
    readonly property string subtitleMode:info[7]===2?"原文":(subTW?"繁體中文":(uiTW?"簡體中文":"简体中文"))+(info[7]===0?" + 原文":"")
    property string editorKey:"F1"
    property string guideKey:"F2"
    property int binding:0
    property bool invalid:false
    readonly property string prompt:invalid?(panel.uiTW?"按鍵不可用，請重試":"按键不可用，请重试"):(panel.uiTW?"按新鍵 · Esc 取消":"按新键 · Esc 取消")
    objectName:"layoutPanel"
    property var info:[1,0,0,0,0,1,27,0,16777215,100,50,95,.3,.4,.4,.2,-1,-1]
    property int mode:0
    property string family
    readonly property int tab:info[3]
    readonly property bool moving:!!info[2]
    readonly property real u:Math.min(width/2560,height/1440)
    readonly property color pink:"#ffa8d1"
    readonly property var tabs:[(panel.uiTW?"人物對白":"人物对白"),"警情卡",(panel.uiTW?"警方對白":"警方对白"),(panel.uiTW?"電台節目":"电台节目"),(panel.uiTW?"歌曲歌詞":"歌曲歌词"),(panel.uiTW?"通用設定":"通用设置")]
    readonly property var rows:tab===5?[(panel.uiTW?"設定快捷鍵":"设置快捷键"),(panel.uiTW?"提示快捷鍵":"提示快捷键"),(panel.uiTW?"字幕語言":"字幕语言"),(panel.uiTW?"介面語言":"界面语言"),(panel.uiTW?"恢復預設鍵位":"恢复默认键位")]:
        [(panel.uiTW?"顯示狀態":"显示状态"),(panel.uiTW?"位置調整":"位置调整"),(panel.uiTW?"字體大小":"字体大小"),(panel.uiTW?"字體顏色":"字体颜色"),tab===1||tab===2?(panel.uiTW?"整體不透明度":"整体不透明度"):"文字不透明度"].concat(tab===0?[panel.uiTW?"路人字幕範圍":"路人字幕范围"]:tab===1||tab===2?["背景不透明度"]:[]).concat(tab===4?(panel.uiTW?["擺放位置","頻譜樣式","頻譜顏色","頻譜不透明度","頻譜亮度"]:["摆放位置","频谱样式","频谱颜色","频谱不透明度","频谱亮度"]):[]).concat(customRGB?(panel.uiTW?["紅色  R","綠色  G","藍色  B"]:["红色  R","绿色  G","蓝色  B"]):[]).concat([(panel.uiTW?"恢復預設設定":"恢复默认设置")])
    readonly property string dock:info[10]<38?(panel.uiTW?"左側":"左侧"):info[10]>62?(panel.uiTW?"右側":"右侧"):info[11]<50?(panel.uiTW?"頂部":"顶部"):"底部"
    component Label:Text {
        font.family:panel.family;font.pixelSize:26;color:"#f6f6ff";verticalAlignment:Text.AlignVCenter
        renderType:Text.CurveRendering
    }
    Rectangle {
        id:menu
        anchors.centerIn:parent;scale:panel.u;visible:!panel.moving
        objectName:"settingsSurface";width:1052;height:348+(panel.rows.length-(panel.tab===1?1:0))*panel.pitch;radius:32;color:"#fa111421";border.color:"#56516a";border.width:2
        Item {
            x:45;y:38;width:120;height:70
            Repeater {
                model:[[6,10,26,57],[26,57,49,6],[47,34,63,59],[63,59,80,21],[80,21,96,46],[96,46,111,7]]
                delegate: Rectangle {
                    required property int index
                    required property var modelData
                    readonly property real dx:modelData[2]-modelData[0]
                    readonly property real dy:modelData[3]-modelData[1]
                    width:Math.sqrt(dx*dx+dy*dy)+9;height:9;radius:4.5
                    x:modelData[0]+dx/2-width/2;y:modelData[1]+dy/2-height/2
                    rotation:Math.atan2(dy,dx)*180/Math.PI
                    color:index<2?"#ffa8d1":"#72efdb";antialiasing:true
                }
            }
        }
        Label {x:179;height:134;text:"ViceWave";font.pixelSize:43;font.bold:true}
        Label {x:420;height:134;text:(panel.uiTW?"罪城聲浪":"罪城声浪");color:panel.pink}
        Label {anchors.right:parent.right;anchors.rightMargin:48;height:134;text:panel.info[4]?(panel.uiTW?"保存失敗 · Esc 重試":"保存失败 · Esc 重试"):(panel.uiTW?"HUD 設定":"HUD 设置");font.pixelSize:24;color:panel.info[4]?panel.pink:"#afb4ca"}
        Rectangle {x:44;y:211;width:964;height:2;color:"#323448"}
        Repeater {
            model:panel.tabs
            Label {
                required property int index
                required property string modelData
                x:46+160*index;y:131;width:160;height:80;horizontalAlignment:Text.AlignHCenter
                text:modelData;color:index===panel.tab?panel.pink:"#afb4ca"
                Rectangle {anchors.horizontalCenter:parent.horizontalCenter;y:78;width:102;height:5;radius:2;color:panel.pink;visible:parent.index===panel.tab}
            }
        }
        Repeater {
            model:panel.rows
            Rectangle {
                id:row
                required property int index
                required property string modelData
                readonly property bool focusRow:index===panel.info[1]
                objectName:"optionRow"+index
                readonly property bool rgb:panel.customRGB && index>=10 && index<=12
                readonly property bool slider:panel.tab!==5&&(index===4||(index===5&&(panel.tab===1||panel.tab===2))
                    ||(panel.tab===4&&(index===8||index===9||rgb)))
                readonly property int limit:rgb?255:panel.tab===4&&index===9?150:100
                readonly property int value:rgb?((panel.spectrum[4]>>((12-index)*8))&255):panel.tab===4&&index===8?panel.spectrum[2]:panel.tab===4&&index===9?panel.spectrum[3]:index===4?panel.info[9]:panel.tab===2?panel.radioBg:panel.cardBg
                readonly property bool change:panel.tab===5?(index===2||index===3):index!==1&&index!==panel.rows.length-1
                visible:panel.tab!==1||index!==3; x:32;y:228+panel.pitch*(index-(panel.tab===1&&index>3?1:0));width:988;height:Math.min(72,panel.pitch-2);radius:15;color:focusRow?"#382638":"transparent"
                Rectangle {visible:row.focusRow;anchors.verticalCenter:parent.verticalCenter;width:6;height:44;radius:3;color:panel.pink}
                Loader {
                    x:490;y:(parent.height-52)/2;width:198;height:52
                    active:panel.tab===4 && row.index===6 && !panel.moving && panel.spectrum[0]!==4
                    sourceComponent:Item {
                        SpectrumStrip {
                            objectName:"spectrumSample"
                            anchors.centerIn:parent;rightSide:true;config:panel.spectrum
                            songInk:"#"+Number(panel.info[8]).toString(16).padStart(6,"0")
                        }
                    }
                }
                Label {
                    visible:panel.customRGB && row.index===7
                    x:510;height:parent.height;text:panel.colorHex;font.pixelSize:23
                    color:"#d4d6e4"
                    Rectangle {x:parent.width+16;anchors.verticalCenter:parent.verticalCenter;width:26;height:26;radius:13
                        color:panel.colorHex;border.color:"#99ffffff";border.width:1}
                }
                Label {x:36;height:parent.height;text:row.modelData;color:row.focusRow?panel.pink:"white"}
                Label {visible:row.change&&row.focusRow;x:444;height:parent.height;text:"‹";font.pixelSize:36;color:panel.pink}
                Label {visible:row.change&&row.focusRow;x:947;height:parent.height;text:"›";font.pixelSize:36;color:panel.pink}
                Label {
                    objectName:"optionValue"+row.index;anchors.right:parent.right;anchors.rightMargin:62;height:parent.height
                    color:row.focusRow?panel.pink:row.index===0&&panel.info[5]&&panel.tab!==5?"#72efdb":"#d4d6e4"
                    text:panel.tab===5?(panel.binding===row.index+1?panel.prompt:[panel.editorKey,panel.guideKey,panel.subtitleMode,panel.uiTW?"繁體中文":"简体中文","Enter"][row.index]):
                        panel.tab===0&&row.index===5?panel.rangeLabel:
                        panel.tab===4&&row.index===6?panel.styleLabel:
                        panel.tab===4&&row.index===7?panel.colorLabel:
                        row.slider?row.value+(row.rgb?"":"%"):!row.change?(row.index===1?(panel.uiTW?"按 Enter 進入":"按 Enter 进入"):"Enter"):
                        [panel.info[5]?(panel.uiTW?"開啓":"开启"):(panel.uiTW?"關閉":"关闭"),"",panel.info[6],"","",panel.dock][row.index]
                }
                Rectangle {
                    visible:row.slider;x:492;anchors.verticalCenter:parent.verticalCenter;width:330;height:10;radius:5;color:"#505167"
                    Rectangle {width:330*row.value/row.limit;height:10;radius:5;color:row.focusRow?panel.pink:"#afb4ca"
                        Rectangle {x:parent.width-12;y:-7;width:24;height:24;radius:12;color:parent.color}}
                }
                Row {
                    visible:panel.tab!==5&&row.index===3;x:621;anchors.verticalCenter:parent.verticalCenter;spacing:24
                    Repeater {
                        model:[0xffffff,0xffd580,0xff91bc,0xd9b1ff,0x9bbeff,0x73f2d0]
                        Rectangle {
                            required property int modelData
                            width:30;height:30;radius:15;color:"#"+modelData.toString(16)
                            Rectangle {visible:parent.modelData===panel.info[8];x:-6;y:-6;width:42;height:42;radius:21;color:"transparent";border.width:2;border.color:parent.color}
                        }
                    }
                }
            }
        }
        Rectangle {x:44;y:parent.height-104;width:964;height:2;color:"#323448"}
        Guide65 {
            family:panel.family;anchors.horizontalCenter:parent.horizontalCenter;y:parent.height-75
            visible:!!panel.info[0]||!!panel.binding
            pairs:panel.binding?[["Esc",(panel.uiTW?"取消改鍵":"取消改键")]]:
                [["Tab",(panel.uiTW?"切換頻道":"切换频道")],["↑ ↓",(panel.uiTW?"選擇":"选择")],["← →",(panel.uiTW?"調整":"调整")],["Enter",(panel.uiTW?"確認":"确认")],["Esc","保存退出"]]
        }
        Label {visible:!panel.info[0]&&!panel.binding;anchors.horizontalCenter:parent.horizontalCenter;y:parent.height-75;height:44;text:panel.guideKey+(panel.uiTW?"  顯示提示":"  显示提示");color:"#afb4ca"}
    }
    Rectangle {
        visible:panel.moving;scale:panel.u;transformOrigin:Item.TopLeft
        width:278;height:48;radius:12;color:panel.pink
        x:panel.tab===1 || panel.tab===2 ? Math.max(0,Math.min(panel.width-width*scale,panel.info[16]*panel.width)) : (panel.info[10]<38 ? panel.width-(width+44)*scale : 44*scale)
        y:panel.tab!==1 && panel.tab!==2 ? (panel.info[11]>50 ? 82*scale : panel.height-130*scale) : panel.info[17]*panel.height<60*scale?panel.height-95*scale:panel.info[17]*panel.height-60*scale
        Label {anchors.centerIn:parent;text:panel.tabs[panel.tab]+(panel.uiTW?"  ·  位置調整":"  ·  位置调整");color:"#211827";font.pixelSize:22}
    }
    Rectangle {
        visible:panel.moving&&!!panel.info[0];anchors.horizontalCenter:parent.horizontalCenter
        scale:panel.u;width:860;height:92;radius:24;color:"#f1101321";border.color:"#49465c"
        y:(panel.info[11]>70?110*scale:panel.height-110*scale)-46
        Guide65 {x:40;y:24;family:panel.family;pairs:[["← ↑ ↓ →",(panel.uiTW?"移動":"移动")],["Enter",(panel.uiTW?"確認":"确认")],["Esc","返回"]]}
        Label {x:704;height:92;text:(panel.uiTW?"長按加速":"长按加速");font.pixelSize:22;color:"#72efdb"}
    }
}
