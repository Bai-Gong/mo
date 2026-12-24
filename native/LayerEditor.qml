import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts
import Baigong.Fang

Rectangle {
    id: panel
    objectName: "layers"
    color: Theme.panel
    property bool history: false
    readonly property var details: backend.info
    readonly property int kind: details.kind ?? 0
    function editText(create, x, y) {
        textBox.adding=create
        draft.text=create ? "" : details.text
        fontPicker.currentIndex=Math.max(0,fontPicker.find(create ? Qt.application.font.family : details.family))
        size.value=create ? 48 : details.size
        textBox.ink=create ? backend.color : details.color
        left.text=String(Math.round(x)); topValue.text=String(Math.round(y))
        textBox.open()
        draft.forceActiveFocus()
    }
    Connections {
        target: backend
        function onTextRequested(location) { panel.editText(true,location.x,location.y) }
    }
    Dialog {
        id: textBox
        objectName: "textBox"
        parent: Overlay.overlay
        anchors.centerIn: parent
        modal: true
        width: 470
        property bool adding: true
        property color ink
        title: adding ? "新增文字图层" : "编辑文字图层"
        standardButtons: Dialog.Ok | Dialog.Cancel
        onAccepted: backend.writeText({value:draft.text,family:fontPicker.currentText,size:size.value,color:ink,x:Number(left.text),y:Number(topValue.text)},adding)
        ColumnLayout {
            width: parent.width
            RowLayout {
                ComboBox { id: fontPicker; model: backend.fonts; Layout.fillWidth: true; Layout.preferredWidth: 180; Accessible.name: "字体"; displayText: currentText }
                SpinBox { id: size; editable: true; from: 4; to: 512; Accessible.name: "文字像素大小" }
                Rectangle {
                    implicitWidth: 40; implicitHeight: 28; radius: 4
                    color: textBox.ink; border.color: Theme.line
                    MouseArea { anchors.fill: parent; onClicked: { textColor.selectedColor=textBox.ink; textColor.open() } }
                    ColorDialog { id: textColor; options: ColorDialog.ShowAlphaChannel; onAccepted: textBox.ink=selectedColor }
                }
            }
            ScrollView {
                Layout.fillWidth: true
                Layout.preferredHeight: 150
                TextArea { id: draft; selectByMouse: true; placeholderText: "输入文字，可换行"; wrapMode: TextEdit.Wrap; textFormat: TextEdit.PlainText }
            }
            RowLayout {
                Caption { text: "X" }
                Field { id: left; validator: IntValidator { bottom: -65536; top: 65536 } Layout.fillWidth: true; Accessible.name: "X 坐标" }
                Caption { text: "Y" }
                Field { id: topValue; validator: IntValidator { bottom: -65536; top: 65536 } Layout.fillWidth: true; Accessible.name: "Y 坐标" }
            }
        }
    }
    ColumnLayout {
        anchors { fill: parent; margins: 12 }
        spacing: 8
        RowLayout {
            Command { text: "图层"; checked: !panel.history; onClicked: panel.history=false }
            Command { text: "历史"; checked: panel.history; onClicked: panel.history=true }
            Item { Layout.fillWidth: true }
            Caption { text: panel.history ? (panel.details.step || 0)+" 步" : (panel.details.layers || []).length+" 层" }
        }
        ListView {
            id: steps
            visible: panel.history
            Layout.fillWidth: true; Layout.fillHeight: true
            model: panel.details.history || []
            currentIndex: panel.details.step ?? -1
            clip: true
            ScrollBar.vertical: ScrollBar {}
            delegate: Command {
                required property int index
                required property string modelData
                width: steps.width-8
                text: (index ? index+"  " : "")+modelData
                checked: index===steps.currentIndex
                opacity: index>steps.currentIndex ? .55 : 1
                onClicked: backend.action("jump",index)
            }
        }
        ColumnLayout {
            visible: !panel.history
            Layout.fillWidth: true; Layout.fillHeight: true
            spacing: 9
            RowLayout {
                ComboBox {
                    Layout.fillWidth: true
                    model: ["正常","正片叠底","滤色","叠加"]
                    Accessible.name: "混合模式"
                    enabled: panel.kind<=1
                    currentIndex: panel.details.mode ?? 0
                    onActivated: i => backend.configure({mode:i})
                }
                Command { text: "＋ 新建"; onClicked: addMenu.popup(0,height)
                    Menu {
                        id: addMenu
                        Repeater {
                            model: ["像素图层","文字图层","亮度","曲线","色相"]
                            MenuItem {
                                required property int index
                                required property string modelData
                                text: modelData
                                onTriggered: {
                                    if(index===1) panel.editText(true,20,20)
                                    else backend.action("add",index)
                                }
                            }
                        }
                    }
                }
            }
            RowLayout {
                Caption { text: "不透明度" }
                Slider {
                    id: opacityControl
                    Layout.fillWidth: true
                    value: panel.details.opacity ?? 1
                    stepSize: .01
                    onPressedChanged: if(!pressed) backend.configure({opacity:value})
                    onMoved: if(!pressed) backend.configure({opacity:value})
                }
                Caption { text: Math.round(opacityControl.value*100)+"%"; Layout.preferredWidth: 36 }
            }
            ListView {
                id: stack
                Layout.fillWidth: true; Layout.fillHeight: true
                Layout.minimumHeight: 85
                model: panel.details.layers || []
                currentIndex: count-(panel.details.active ?? 0)-1
                clip: true
                ScrollBar.vertical: ScrollBar {}
                delegate: Rectangle {
                    id: row
                    required property var modelData
                    required property int index
                    width: stack.width-6; height: 38
                    color: stack.currentIndex===index ? Theme.soft : "transparent"
                    radius: 5
                    RowLayout {
                        anchors { fill: parent; leftMargin: 2; rightMargin: 6 }
                        Command { text: row.modelData.visible ? "●" : "○"; hint: row.modelData.visible ? "隐藏图层" : "显示图层"; onClicked: backend.action("toggle",row.modelData.key) }
                        Label {
                            text: row.modelData.name
                            textFormat: Text.PlainText
                            elide: Text.ElideRight
                            Layout.fillWidth: true
                            opacity: row.modelData.visible ? 1 : .5
                            MouseArea {
                                anchors.fill: parent
                                onClicked: backend.action("activate",row.modelData.key)
                                onDoubleClicked: if(row.modelData.kind===1) panel.editText(false,panel.details.x,panel.details.y)
                            }
                        }
                        Caption { text: ["像素","文字","亮度","曲线","色相"][row.modelData.kind] }
                    }
                }
            }
            RowLayout {
                Command { text: "上移"; enabled: stack.currentIndex>0; onClicked: backend.action("move",panel.details.active+1) }
                Command { text: "下移"; enabled: panel.details.active>0; onClicked: backend.action("move",panel.details.active-1) }
                Item { Layout.fillWidth: true }
                Command { text: "删除"; enabled: stack.count>1; destructive: true; onClicked: backend.action("remove") }
            }
            Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: Theme.line }
            Field {
                Layout.fillWidth: true; maximumLength: 100; Accessible.name: "图层名"
                text: panel.details.name || ""
                onEditingFinished: { if(text.trim().length) backend.configure({name:text}); text=Qt.binding(() => panel.details.name || "") }
            }
            Command {
                visible: panel.kind===1
                text: "编辑文字、字体和位置"
                Layout.fillWidth: true
                primary: true
                onClicked: panel.editText(false,panel.details.x,panel.details.y)
            }
            Curves { visible: panel.kind===3; Layout.fillWidth: true }
            RowLayout {
                visible: panel.kind===2 || panel.kind===4
                Caption { text: panel.kind===2 ? "亮度" : "色相" }
                Slider {
                    id: strength
                    Layout.fillWidth: true
                    from: panel.kind===2 ? -1 : -360
                    to: -from
                    stepSize: panel.kind===2 ? .01 : 1
                    value: panel.details.amount ?? 0
                    onPressedChanged: if(!pressed) backend.configure({amount:value})
                    onMoved: if(!pressed) backend.configure({amount:value})
                }
                Caption { text: panel.kind===2 ? Math.round(strength.value*100)+"%" : Math.round(strength.value)+"°"; Layout.preferredWidth: 40 }
            }
        }
    }
}
