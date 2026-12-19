import QtQuick
Rectangle {
    id:guide
    property string guideKey:"F2"
    objectName:"keyGuide"
    property int mode:0
    property string family
    property real u:1
    property bool bottomEdge:(mode & 8)!==0
    readonly property string channel:["路人对白","警情卡","电台节目","歌曲歌词","警方对白"][mode&7] || "路人对白"
    width:1040*u
    height:202*u
    x:(parent.width-width)/2
    y:bottomEdge ? parent.height-height-28*u : 28*u
    radius:15*u
    color:"#ef11151f"
    border.width:Math.max(1,u)
    border.color:"#557f879d"
    component Label: Text {
        font.family:guide.family
        font.pixelSize:Math.round(17*guide.u)
        color:"#e9eaf0"
        verticalAlignment:Text.AlignVCenter
        renderType:Text.CurveRendering
    }
    component Cap: Rectangle {
        property string title
        width:Math.max(30*guide.u,cap.implicitWidth+16*guide.u)
        height:29*guide.u
        radius:5*guide.u
        color:"#303442"
        border.color:"#646879"
        Label {
            id:cap
            anchors.centerIn:parent
            text:parent.title
            font.pixelSize:Math.round(15*guide.u)
            color:"#fffaff"
        }
    }
    Row {
        x:24*guide.u
        y:14*guide.u
        spacing:14*guide.u
        Label {height:30*guide.u;text:"HUD 布局快捷键";font.pixelSize:Math.round(21*guide.u);color:"white"}
        Rectangle {
            height:30*guide.u;width:badge.implicitWidth+22*guide.u;radius:15*guide.u;color:"#412a3c"
            Label { id:badge;anchors.centerIn:parent;text:"已选  ·  "+guide.channel;color:"#ffc0dd";font.pixelSize:Math.round(15*guide.u) }
        }
    }
    Row {
        anchors.right:parent.right;anchors.rightMargin:24*guide.u
        y:14*guide.u;spacing:10*guide.u
        Cap {title:guide.guideKey}
        Label {text:"显示 / 隐藏提示";height:30*guide.u;color:"#c0c4d3";font.pixelSize:Math.round(15*guide.u)}
    }
    Rectangle {x:24*guide.u;y:56*guide.u;width:parent.width-48*guide.u;height:Math.max(1,guide.u);color:"#353a47"}
    Grid {
        x:24*guide.u;y:71*guide.u
        columns:4;rowSpacing:11*guide.u
        Repeater {
            model:[
                ["拖动内容","移动位置"],["方向键","微调位置"],["1 – 4","选择频道"],["Ctrl + Z","撤销"],
                ["拖动四角","调整大小"],["Shift + 方向键","大步移动"],["再按 2","切换警情卡 / 对白"],["Ctrl + Y","重做"],
                ["+ / −","调整字号"],["R","重置选区"],["Esc","取消"],["Enter","保存并退出"]]
            delegate:Row {
                required property var modelData
                width:249*guide.u
                spacing:10*guide.u
                Cap {title:parent.modelData[0]}
                Label {height:29*guide.u;text:parent.modelData[1];color:parent.modelData[0]==="Enter"?"#ffb8d8":"#e9eaf0"}
            }
        }
    }
}
