import QtQuick
Item {
    id:panel
    property int cardBg:60
    property string editorKey:"F1"
    property string guideKey:"F2"
    property int binding:0
    property bool invalid:false
    readonly property string prompt:invalid?"按键不可用，请重试":"按新键 · Esc 取消"
    objectName:"layoutPanel"
    property var info:[1,0,0,0,0,1,27,0,16777215,100,50,95,.3,.4,.4,.2,-1,-1]
    property int mode:0
    property string family
    readonly property int hover:info[1]-1
    readonly property color pink:"#ffc1df"
    readonly property int group:mode&7
    component Label: Text {
        font.family:panel.family
        font.pixelSize:15
        renderType:Text.CurveRendering
        verticalAlignment:Text.AlignVCenter
        horizontalAlignment:Text.AlignHCenter
        color:"#f2f1f7"
    }
    component Button: Rectangle {
        id:btn
        property int keyIndex
        property string title
        property bool selected:false
        property bool filled:false
        property bool tab:false
        property bool over:panel.hover===keyIndex
        property bool dim:false
        height:36
        radius:8
        color:filled?(over?"#ffdbeb":"#ffc0de"):selected?(over?"#603c55":"#493047"):over?"#3b4051":tab?"transparent":"#262b38"
        border.width:tab&&!selected?0:1
        border.color:filled?"transparent":selected?"#a36386":"#43495a"
        opacity:dim ? .42 : 1
        Label {
            anchors.centerIn:parent
            font.pixelSize:btn.tab?16:15
            text:btn.title
            color:btn.filled?"#251724":btn.selected?panel.pink:btn.tab?"#c7ccd9":"#f3f2f8"
        }
    }
    Rectangle {
        id:card
        x:panel.info[12]*panel.width
        y:panel.info[13]*panel.height
        width:712;height:254
        transformOrigin:Item.TopLeft
        scale:panel.width*panel.info[14]/712
        radius:16
        color:"#f5111520"
        border.color:"#696779"
        Grid {
            x:23;y:22;columns:2;spacing:5
            Repeater {model:6; Rectangle {width:4;height:4;radius:2;color:panel.hover===0?panel.pink:"#8991a5"}}
        }
        Repeater {
            model:["人物对白",panel.group===4?"警方对白":"警情卡","电台节目","歌曲歌词"]
            Button {
                required property int index
                required property string modelData
                x:54+108*index;y:15;width:104;height:38
                tab:true
                keyIndex:index+1
                selected:(panel.group===4?1:panel.group)===index
                title:modelData
            }
        }
        Button {x:494;y:16;width:64;keyIndex:5;title:"撤销";dim:!panel.info[2]}
        Button {x:562;y:16;width:64;keyIndex:6;title:"重做";dim:!panel.info[3]}
        Button {x:630;y:16;width:68;keyIndex:7;title:"居中"}
        Repeater {
            model:[["显隐",14],["字号",84],["语言",200],[panel.group===4?"对白文字颜色":panel.group===1?"卡片文字颜色":"文字颜色",275],[panel.group===1||panel.group===4?"整体不透明度":"不透明度",548]]
            Label {required property var modelData;x:modelData[1];y:62;height:18;font.pixelSize:12;color:"#adb3c6";text:modelData[0]}
        }
        Button {x:14;y:85;width:62;keyIndex:8;title:panel.info[5]?"显示":"隐藏";selected:!!panel.info[5]}
        Button {x:84;y:85;width:32;keyIndex:9;title:"−"}
        Label {x:116;y:85;width:38;height:36;text:panel.info[6];font.pixelSize:18;color:panel.pink}
        Button {x:154;y:85;width:32;keyIndex:10;title:"+"}
        Button {x:194;y:85;width:66;keyIndex:11;title:["双语","简中","原文"][panel.info[7]]}
        Repeater {
            model:[0xffffff,0xffd580,0xff91bc,0xd9b1ff,0x9bbeff,0x73f2d0]
            Rectangle {
                required property int index
                required property int modelData
                x:270+34*index;y:88;width:30;height:30;radius:15
                color:"transparent"
                border.width:2
                border.color:panel.info[8]===modelData?panel.pink:panel.hover===12+index?"#808798":"transparent"
                Rectangle {anchors.centerIn:parent;width:21;height:21;radius:11;color:"#"+parent.modelData.toString(16).padStart(6,"0")}
            }
        }
        Label {x:646;y:85;height:36;width:52;color:panel.pink;text:panel.info[9]+"%"}
        Rectangle {x:548;y:100;width:90;height:6;radius:3;color:"#444959"
            Rectangle {width:parent.width*panel.info[9]/100;height:6;radius:3;color:panel.pink
                Rectangle {x:parent.width-7;y:-4;width:14;height:14;radius:7;color:"#fff0f8"}
            }
        }
        Rectangle {x:505;y:91;width:1;height:24;color:"#424855"}
        Rectangle {x:16;y:138;height:1;width:680;color:"#373c4c"}
        Label {x:15;y:155;height:42;color:panel.info[4]?"#ff859f":"#c4cad8";text:panel.info[4]?"保存失败":"X  "+panel.info[10]+"%     Y  "+panel.info[11]+"%"}
        Button {visible:panel.group===3;x:200;y:158;width:64;keyIndex:22;title:"贴左";selected:panel.info[10]===0}
        Button {visible:panel.group===3;x:269;y:158;width:64;keyIndex:23;title:"贴右";selected:panel.info[10]===100}
        Item {
            visible:panel.group===1
            x:200;y:153;width:124;height:44
            Label {text:"卡片背景";font.pixelSize:12;height:18;color:"#bec5d7"}
            Label {anchors.right:parent.right;text:panel.cardBg+"%";height:18;font.pixelSize:13;color:panel.pink}
            Rectangle {y:26;width:124;height:5;radius:3;color:"#444959"
                Rectangle {width:parent.width*panel.cardBg/100;height:5;radius:3;color:panel.pink
                    Rectangle {x:parent.width-6;y:-4;width:13;height:13;radius:7;color:"#fff0f8"}
                }
            }
        }
        Label {visible:panel.group!==3 && panel.group!==1;x:188;y:155;width:148;height:42;font.pixelSize:13;color:"#a4abbd";text:panel.group===1||panel.group===4?"按 2 切换警情卡":"方向键微调"}
        Button {x:342;y:158;width:128;keyIndex:19;title:"重置选区"}
        Button {x:500;y:158;width:92;keyIndex:20;title:"取消"}
        Button {x:14;y:206;width:260;keyIndex:24;selected:panel.binding===1;title:selected?panel.prompt:"HUD 设置     "+panel.editorKey}
        Button {x:282;y:206;width:260;keyIndex:25;selected:panel.binding===2;title:selected?panel.prompt:"键位提示     "+panel.guideKey}
        Button {x:550;y:206;width:148;keyIndex:26;title:"恢复默认键位"}
        Button {x:600;y:158;width:98;keyIndex:21;title:"保存退出";filled:true}
    }
    Item {
        visible:panel.info[16]>=0
        x:panel.info[16]*panel.width;y:panel.info[17]*panel.height
        scale:Math.max(1,panel.height/1080)
        Rectangle {x:-10;y:-2;width:21;height:5;radius:2;color:panel.pink;border.color:"#151521"}
        Rectangle {x:-2;y:-10;width:5;height:21;radius:2;color:panel.pink;border.color:"#151521"}
    }
}
