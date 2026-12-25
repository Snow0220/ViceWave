import QtQuick
Item {
    id: lane
    property bool broadcastMotion: false
    property bool replacing: false
    property var entry: null
    property var shown: null
    property real px: 26
    property string family
    property color ink: "#fafafa"
    property real u: 1
    readonly property real inkWidth:body.inkWidth
    height:shown ? body.measuredHeight+8*px/27 : 0
    function install() {
        shown=entry
        if(!shown) return
        body.opacity=0
        body.y=broadcastMotion ? 6*u : replacing ? 0 : 3*u
        enter.restart()
    }
    onEntryChanged: {
        if(JSON.stringify(entry)===JSON.stringify(shown) && !exitAnim.running)return
        replacing=!broadcastMotion && !!shown && !!entry
        enter.stop()
        exitAnim.stop()
        if(shown && body.opacity>0)exitAnim.restart()
        else install()
    }
    ParallelAnimation {
        id: enter
        NumberAnimation {target:body;property:"opacity";to:1;duration:lane.broadcastMotion ? 180 : lane.replacing ? 120 : 140;easing.type:Easing.OutCubic}
        NumberAnimation {target:body;property:"y";to:0;duration:lane.broadcastMotion ? 180 : lane.replacing ? 120 : 140;easing.type:Easing.OutCubic}
    }
    ParallelAnimation {
        id: exitAnim
        NumberAnimation {target:body;property:"opacity";to:0;duration:lane.replacing ? 60 : 100}
        NumberAnimation {target:body;property:"y";to:lane.broadcastMotion ? -4*lane.u : 0;duration:lane.replacing ? 60 : 100;easing.type:Easing.InCubic}
        onFinished: lane.install()
    }
    GameSubCaption {
        id:body
        width:parent.width
        height:parent.height
        opacity:0
        uiFont:lane.family
        primaryInk:lane.ink
        displayMode:2
        videoRect:Qt.rect(0,0,1920,1080)
        placement:({x:0,y:0,width:width*27/Math.max(1,lane.px),height:height*27/Math.max(1,lane.px),scale:lane.px/27})
        caption:lane.shown ? ({translation:lane.shown.main,original:lane.shown.second,prefix:lane.shown.prefix,tint:lane.shown.tint}) : null
    }
}
