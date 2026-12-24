import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Baigong.Fang

ColumnLayout {
    id: root
    property var nodes: []
    property int drag: -1
    function reload() {
        drag=-1
        nodes=backend.info.curve || []
        graph.requestPaint()
    }
    Component.onCompleted: reload()
    Connections {
        target: backend
        function onChanged() { root.reload() }
    }
    RowLayout {
        Caption { text: "曲线 · 单击添加，右键删除"; Layout.fillWidth: true }
        Command { text: "重置"; onClicked: backend.configure({curve:[[0,0],[255,255]]}) }
    }
    Rectangle {
        Layout.fillWidth: true
        implicitHeight: 170
        radius: 5
        color: Theme.raised
        border.color: Theme.line
        Canvas {
            id: graph
            anchors.fill: parent
            anchors.margins: 10
            property color shade: Theme.accent
            onShadeChanged: requestPaint()
            onPaint: {
                const c=getContext("2d")
                c.reset()
                c.lineWidth=1
                c.strokeStyle=Theme.line
                c.beginPath()
                for(let i=0;i<=4;i++) {
                    c.moveTo(width*i/4,0); c.lineTo(width*i/4,height)
                    c.moveTo(0,height*i/4); c.lineTo(width,height*i/4)
                }
                c.moveTo(0,height); c.lineTo(width,0)
                c.stroke()
                if(root.nodes.length<2) return
                const values=backend.evaluate(root.nodes)
                c.beginPath()
                c.strokeStyle=shade
                c.lineWidth=2
                for(let i=0;i<values.length;i++) {
                    let x=width*i/255, y=height*(1-values[i]/255)
                    if(!i) c.moveTo(x,y)
                    else c.lineTo(x,y)
                }
                c.stroke()
                for(const point of root.nodes) {
                    c.beginPath()
                    c.arc(width*point[0]/255,height*(1-point[1]/255),4,0,2*Math.PI)
                    c.fillStyle=Theme.raised; c.fill(); c.stroke()
                }
            }
            MouseArea {
                anchors.fill: parent
                anchors.margins: -6
                acceptedButtons: Qt.LeftButton | Qt.RightButton
                function coord(m) {
                    return [Math.round(Math.max(0,Math.min(255,(m.x-6)*255/graph.width))),
                            Math.round(Math.max(0,Math.min(255,255-(m.y-6)*255/graph.height)))]
                }
                onPressed: m => {
                    let list=Array.from(root.nodes)
                    const a=coord(m)
                    const hit=list.findIndex(p => Math.hypot((p[0]-a[0])*graph.width/255,(p[1]-a[1])*graph.height/255)<10)
                    if(m.button===Qt.RightButton) {
                        if(hit>=0 && list.length>2) {
                            list.splice(hit,1)
                            backend.configure({curve:list})
                        }
                        return
                    }
                    if(hit>=0) root.drag=hit
                    else if(list.length<16 && !list.some(p => p[0]===a[0])) {
                        list.push(a)
                        list.sort((p,q) => p[0]-q[0])
                        root.nodes=list
                        root.drag=list.findIndex(p=>p[0]===a[0])
                        graph.requestPaint()
                    }
                }
                onPositionChanged: m => {
                    const i=root.drag
                    if(i<0) return
                    let list=Array.from(root.nodes), p=coord(m)
                    if(i>0) p[0]=Math.max(p[0],list[i-1][0]+1)
                    if(i+1<list.length) p[0]=Math.min(p[0],list[i+1][0]-1)
                    list[i]=p
                    root.nodes=list
                    graph.requestPaint()
                }
                onReleased: {
                    if(root.drag>=0) backend.configure({curve:root.nodes})
                    root.drag=-1
                }
                onCanceled: root.reload()
            }
        }
    }
}
