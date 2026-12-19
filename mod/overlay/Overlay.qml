// SPDX-License-Identifier: GPL-3.0-only
import QtQuick
Item {
    id: root
    property int route: 0
    property int cardBg:60
    property int cardInk:0xffffff
    property int voiceInk:0xffffff
    property real clock: 0
    property var policeData: ({})
    property var dialogue: ({lines:[], x:50, y:90, size:27, opacity:100, color:"#fafafa"})
    property bool test: false
    readonly property real unit: Math.min(width/1920,height/1080)
    FontLoader { id: fontSC; source: "fonts/SourceHanSansSC-Medium.otf" }
    Loader {
        anchors.fill: parent
        id:policeHost
        readonly property bool requested:root.route===3 || (root.route===1 && !!root.policeData.live)
        visible:requested
        active:false
        onRequestedChanged:{
            if(requested){retire.stop();active=true}
            else retire.restart()
        }
        Timer { id:retire;interval:450;onTriggered:if(!policeHost.requested)policeHost.active=false }
        sourceComponent: PoliceChannelOverlay {
            currentTimeSec: root.clock
            cardBackground:root.cardBg/100
            cardInkColor:"#"+root.cardInk.toString(16).padStart(6,"0")
            voiceInkColor:"#"+root.voiceInk.toString(16).padStart(6,"0")
            showSourceText: true
            opacity: (root.policeData.opacity??100)/100
            property real zoom:Math.max(.5,Math.min(1.78,(root.policeData.size??27)/27))
            property real ax:(root.policeData.x??2)/100
            property real ay:(root.policeData.y??4)/100
            property real rx:(root.policeData.rx??2)/100
            property real ry:(root.policeData.ry??58)/100
            statusPlacement:({x:ax,y:ay,scale:zoom,rightSide:ax>.5,lowerHalf:ay>.5})
            radioPlacement:({x:rx,y:ry,scale:(root.policeData.voiceSize||root.policeData.size||27)/27,rightSide:rx>.5,lowerHalf:false})
            captions:root.policeData.captions || null
            status: root.policeData.status || null
            caption: root.policeData.caption || null
            reducedMotion: false
        }
    }
    property var obstacle: [0,0,0,0]
    readonly property real captionTop: lines.y
    readonly property real captionBottom: lines.y + lines.height
    onRouteChanged: if (route !== 1) { restore.stop(); motion.stop(); lines.shift=0 }
    Timer {
        id: restore
        interval: 300
        onTriggered: if (lines.desired === 0) lines.moveTo(0)
    }
    NumberAnimation { id: motion; target: lines; property: "shift"; easing.type: Easing.OutCubic }
    Item {
        id: lines
        readonly property real inkWidth:Math.max(first.inkWidth,other.inkWidth)
        visible: root.route === 1
        width: root.width * .76
        x: Math.round(Math.max(inkWidth/2,Math.min(root.width-inkWidth/2,root.width*root.dialogue.x/100))-width/2)
        readonly property real mainHeight: first.height || other.height
        height: first.height + other.height + (first.height && other.height ? 6*root.unit : 0)
        readonly property real baseY: Math.max(0,Math.min(root.height-height, root.height*root.dialogue.y/100-height+mainHeight/2))
        property real shift: 0
        y: Math.max(0,Math.min(root.height-height,baseY+shift))
        readonly property real desired: {
            const b=root.obstacle
            if(root.route!==1 || !height || !b[2] || !b[3]) return 0
            let ink=Math.max(first.inkWidth,other.inkWidth)
            const gap=Math.ceil(16*root.unit), cx=x+width/2, half=ink/2+2
            const top=b[1]*root.height, bottom=(b[1]+b[3])*root.height
            if(cx+half<=b[0]*root.width || cx-half>=(b[0]+b[2])*root.width ||
               baseY+height<=top || baseY>=bottom) return 0
            const up=Math.floor(top-gap-height), down=Math.ceil(bottom+gap)
            if(up>=root.height*.025) return up-baseY
            if(down+height<=root.height*.975) return down-baseY
            return 0
        }
        function moveTo(value) {
            motion.stop()
            motion.from=shift
            motion.to=value
            motion.duration=value===0 ? 300 : 180
            motion.start()
        }
        onDesiredChanged: {
            if (root.route!==1) return
            restore.stop()
            if(desired) moveTo(desired)
            else if(shift || motion.running) restore.restart()
        }
        opacity: root.dialogue.opacity/100
        Voice64 {
            id:first
            width:parent.width
            y:parent.height-height
            entry: root.route===1 ? root.dialogue.first || null : null
            family:fontSC.name
            u:root.unit
            px:root.dialogue.size*u
            ink:root.dialogue.color
        }
        Voice64 {
            id:other
            width:parent.width
            entry: root.route===1 ? root.dialogue.other || null : null
            family:fontSC.name
            u:root.unit
            px:root.dialogue.size*u*.9
            ink:root.dialogue.color
            property real expansion: entry ? 1 : 0
            Behavior on expansion {NumberAnimation {duration:other.entry?220:200;easing.type:Easing.OutCubic}}
            y:(1-expansion)*height*.45
            opacity:expansion
        }
    }
    property var broadcast: dialogue.cast || null
    Voice64 {
        id:program

        property var look: ({x:50,y:80,size:27,color:"#fafafa",opacity:100})
        Connections {target:root; function onBroadcastChanged(){if(root.broadcast)program.look=root.broadcast}}
        visible:root.route===1
        entry:visible ? root.broadcast?.line || null : null
        width:root.width*.76
        family:fontSC.name
        u:root.unit
        px:look.size*u
        ink:look.color
        opacity:look.opacity/100
        x:Math.round(Math.max(inkWidth/2,Math.min(root.width-inkWidth/2,root.width*look.x/100))-width/2)
        readonly property real base:Math.min(root.height-height,root.height*look.y/100-height/2)
        y:Math.round(Math.max(0,lines.height && base+height>lines.y-12*u && base<lines.y+lines.height+12*u ? lines.y-height-12*u : base))
    }
    Loader {
        anchors.fill:parent
        active:root.route===1 && !!root.dialogue.song
        sourceComponent: RadioLyricsOverlay {
            property var settings:root.dialogue.song || ({})
            songInk:settings.color || "#ffffff"
            music:settings.music || null
            displayMode:settings.mode??2
            opacity:(settings.opacity??100)/100
            property real anchorX:(settings.x??87)/100
            position:anchorX<.38?"left":anchorX>.62?"right":"bottom"
            property real zoom:Math.min((settings.size??27)/27,root.width/Math.max(1,root.unit)/(horizontal?1120:410))
            property real sx:zoom*root.unit/Math.max(1,root.width)
            property real sy:zoom*root.unit/Math.max(1,root.height)
            property real fw:horizontal?1076:396
            property real fh:horizontal?100:416
            property real wantedY:(settings.y??49)/100-(horizontal?50:247)*sy
            property real leftEdge:horizontal ? anchorX*(1-fw*sx) : anchorX*(1-360*sx)-18*sx
            function limitY(item,desired){
                if(!item.height || item.x+item.width/2+item.inkWidth/2<leftEdge*root.width ||
                    item.x+item.width/2-item.inkWidth/2>(leftEdge+fw*sx)*root.width)return desired
                let top=item.y/Math.max(1,root.height)
                return desired+fh*sy>top && desired<top+item.height/root.height && top>fh*sy+.02 ? top-fh*sy-.012:desired
            }
            property real topEdge:Math.max(0,Math.min(1-fh*sy,limitY(program,limitY(lines,wantedY))))
            Behavior on topEdge {NumberAnimation {duration:180;easing.type:Easing.OutCubic}}
            placement:({x:leftEdge,y:topEdge,width:fw,height:fh,scale:zoom})
        }
    }
    Rectangle {
        anchors.horizontalCenter: parent.horizontalCenter
        y: (root.route===1?72:16)*root.unit
        width: label.width+36; height: label.height+14; radius: 5
        visible: root.route===3 || (root.route===1 && root.test)
        color:"#dd10131c"
        Text {
            id: label
            anchors.centerIn: parent
            font.pixelSize: Math.max(12, Math.round(19*root.unit))
            color:"#fff"
            text: "ViceWave V2.0  QT  |  "+Math.round(root.width*Screen.devicePixelRatio)+" x "+Math.round(root.height*Screen.devicePixelRatio)+"  |  Ctrl+Alt+O  Native"
        }
    }
    property var shortcuts:[112,113,0,0]
    function keyName(b){
        let k=b&255
        return (b&512?"Ctrl+":"")+(b&1024?"Alt+":"")+(b&256?"Shift+":"")+(k>=112?"F"+(k-111):String.fromCharCode(k))
    }
    readonly property string editorKey:keyName(shortcuts[0])
    readonly property string guideKey:keyName(shortcuts[1])
    property bool hint:false
    Rectangle {
        id:help
        objectName:"startupHint"
        readonly property bool showing:root.route===1 && root.hint && !root.test
        width:keys.implicitWidth+44*u
        height:58*u
        readonly property real u:Math.max(.6,Math.min(root.unit,root.width/510))
        anchors.horizontalCenter:parent.horizontalCenter
        y:Math.max(root.height*.065,program.visible && program.height && program.y<root.height*.14 ? program.y+program.height+14*u : 0) - (1-opacity)*9*u
        opacity:showing?1:0
        visible:opacity>0
        Behavior on opacity {NumberAnimation {duration:260;easing.type:Easing.OutCubic}}
        color:"#e612141c"
        border.color:"#55ffffff"
        border.width:Math.max(1,u)
        radius:12*u
        z:20
        Row {
            id:keys
            anchors.centerIn:parent
            spacing:8*help.u
            Canvas {
                width:46*help.u;height:30*help.u
                onWidthChanged:requestPaint()
                onPaint:{
                    let c=getContext("2d")
                    c.reset();c.scale(width/46,height/30)
                    c.lineJoin="round";c.lineCap="round";c.lineWidth=3.4
                    c.strokeStyle="#ff91be";c.beginPath();c.moveTo(2,6);c.lineTo(10,24);c.lineTo(20,3);c.stroke()
                    c.strokeStyle="#91f2df";c.beginPath();c.moveTo(19,14);c.lineTo(24,25);c.lineTo(30,10);c.lineTo(36,22);c.lineTo(44,5);c.stroke()
                }
            }
            Text {
                text:"ViceWave · 罪城声浪";font.family:fontSC.name;font.bold:true
                font.pixelSize:Math.round(17*help.u);height:30*help.u;verticalAlignment:Text.AlignVCenter;color:"#faf5fc"
            }
            Item {width:22*help.u;height:30*help.u
                Rectangle {anchors.centerIn:parent;width:1;height:21*help.u;color:"#575565"}
            }
            Repeater {
                model:root.editorKey.split("+").join(" + ").split(" ")
                delegate:Rectangle {
                    required property string modelData
                    property bool plus:modelData==="+"
                    height:30*help.u
                    width:keyText.implicitWidth+(plus?0:17*help.u)
                    radius:5*help.u
                    color:plus?"transparent":"#343541"
                    border.color:plus?"transparent":"#706675"
                    Text {
                        id:keyText
                        anchors.centerIn:parent
                        text:parent.modelData
                        color:parent.plus?"#a6a6ae":"#ffc3df"
                        font.family:fontSC.name
                        font.pixelSize:Math.round(17*help.u)
                    }
                }
            }
            Text {
                text:"打开字幕 HUD 设置"
                leftPadding:7*help.u
                height:30*help.u
                verticalAlignment:Text.AlignVCenter
                color:"#fafafa"
                font.family:fontSC.name
                font.pixelSize:Math.round(19*help.u)
            }
        }
    }
    property int guideState:0
    property var panelData:[1,0,0,0,0,1,27,0,16777215,100,50,95,.3,.4,.4,.2,-1,-1]
    Loader {
        anchors.fill:parent
        active:root.route===2
        sourceComponent:Item {
            Guide65 {guideKey:root.guideKey;visible:!!root.panelData[0];u:root.unit;family:fontSC.name;mode:root.guideState}
            Panel66 {cardBg:root.cardBg;editorKey:root.editorKey;guideKey:root.guideKey;binding:root.shortcuts[2];invalid:!!root.shortcuts[3];anchors.fill:parent;family:fontSC.name;mode:root.guideState;info:root.panelData}
        }
    }
}
