import QtQuick
Row {
    id:g
    objectName:"keyGuide"
    property var pairs:[]
    property string family
    spacing:44
    Repeater {
        model:g.pairs
        Row {
            required property var modelData
            spacing:14
            Rectangle {
                width:Math.max(46,key.width+26);height:44;radius:10;color:"#292d41";border.color:"#555970"
                Text {id:key;anchors.centerIn:parent;text:modelData[0];color:"white";font.family:g.family;font.pixelSize:22}
            }
            Text {height:44;verticalAlignment:Text.AlignVCenter;text:modelData[1];color:"#d4d6e4";font.family:g.family;font.pixelSize:22}
        }
    }
}
