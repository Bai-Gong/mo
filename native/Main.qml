import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs
import Baigong.Fang
import Baigong.Mo

Workspace {
    id: root
    readonly property bool opened: backend.index>=0
    readonly property var doc: backend.info
    readonly property var tools: ["hand","eyedropper","rect","ellipse","lasso","brush","eraser","crop","text"]
    property string message: ""
    property bool allowQuit: false
    title: (opened ? doc.title+"  —  " : "")+"百工·墨"
    openFilters: ["图像 (*.png *.jpg *.jpeg)"]
    multiple: FileDialog.OpenFiles
    onFilesChosen: files => { for(const f of files) backend.open(f) }
    statusText: backend.busy ? "正在处理图像…" : message || backend.pixel || (opened ? doc.width+" × "+doc.height+" px    "+doc.profile : "拖入 PNG 或 JPEG")
    detailText: !opened ? "" : (doc.selected ? "选区已启用    " : "") + "RGBA 8 位    " + Math.round(surface.zoom*100)+"%"
    onClosing: event=>{
        if(backend.busy) { event.accepted=false; return }
        if(backend.modified&&!allowQuit) { event.accepted=false; discard.tab=-1; discard.open() }
    }
    Connections {
        target: backend
        function onFailed(reason) { root.report(reason) }
        function onNotice(detail) { root.message=detail; timer.restart() }
    }
    Timer { id: timer; interval: 3500; onTriggered: root.message="" }
    function closeTab(index) {
        if(index<0 || backend.busy) return
        if(backend.tabs[index].dirty) { discard.tab=index; discard.open() }
        else backend.close(index)
    }
    Dialog {
        id: discard
        property int tab: -1
        title: tab<0 ? "放弃所有未导出的改动？" : "放弃这张图片未导出的改动？"
        modal: true
        anchors.centerIn: parent
        standardButtons: Dialog.Discard | Dialog.Cancel
        onDiscarded: {
            close()
            if(tab<0) { root.allowQuit=true; root.close() }
            else backend.close(tab)
        }
    }
    Dialog {
        id: createDoc
        title: "新建图像"
        width: 360; modal: true
        anchors.centerIn: parent
        standardButtons: Dialog.Ok | Dialog.Cancel
        onAccepted: backend.create(pxW.value,pxH.value,["#ffffff","transparent",backend.color][back.currentIndex])
        GridLayout {
            columns: 2; width: parent.width
            Label { text: "宽度  (px)" }
            SpinBox { id: pxW; Layout.fillWidth: true; from: 1; to: 16384; value: 1280; editable: true }
            Label { text: "高度  (px)" }
            SpinBox { id: pxH; Layout.fillWidth: true; from: 1; to: 16384; value: 800; editable: true }
            Label { text: "背景" }
            ComboBox { id: back; Layout.fillWidth: true; model: ["白色","透明","前景色"] }
        }
    }
    function save(png) {
        output.png=png
        if(png) output.open()
        else jpeg.open()
    }
    Dialog {
        id: jpeg
        modal: true
        anchors.centerIn: parent
        title: "JPEG 不保留透明通道"
        standardButtons: Dialog.Ok | Dialog.Cancel
        onAccepted: output.open()
        RowLayout {
            Label { text: "质量" }
            SpinBox { id: quality; from: 1; to: 100; value: 92; editable: true }
        }
    }
    FileDialog {
        id: output
        property bool png: true
        title: "另存合成图像 · 不含图层"
        fileMode: FileDialog.SaveFile
        defaultSuffix: png ? "png" : "jpg"
        nameFilters: png ? ["PNG (*.png)"] : ["JPEG (*.jpg *.jpeg)"]
        onAccepted: backend.save(selectedFile,quality.value)
    }
    ColorDialog { id: tint; options: ColorDialog.ShowAlphaChannel; onAccepted: backend.color=selectedColor }
    Action { id: fresh; text: "新建"; shortcut: StandardKey.New; onTriggered: createDoc.open() }
    Action { id: openFile; text: "打开"; shortcut: StandardKey.Open; onTriggered: root.chooseFiles() }
    Action { id: exportPng; text: "另存 PNG"; shortcut: StandardKey.Save; enabled: root.opened; onTriggered: root.save(true) }
    Action { id: undo; text: "撤销"; shortcut: StandardKey.Undo; enabled: root.opened && root.doc.step>0; onTriggered: backend.action("undo") }
    Action { id: redo; text: "重做"; shortcut: StandardKey.Redo; enabled: root.opened && root.doc.step+1<(root.doc.history || []).length; onTriggered: backend.action("redo") }
    Action { id: fill; text: "填充"; shortcut: "Alt+Backspace"; enabled: root.doc.kind===0; onTriggered: backend.action("fill") }
    Action { id: clear; text: "取消选择"; shortcut: "Ctrl+D"; enabled: !!root.doc.selected; onTriggered: backend.action("none") }
    Action { id: fit; text: "适合窗口"; shortcut: "Ctrl+0"; onTriggered: surface.scaleTo(0) }
    menuBar: MenuBar {
        enabled: !backend.busy
        Menu {
            title: "文件"
            MenuItem { action: fresh }
            MenuItem { action: openFile }
            MenuItem { action: exportPng }
            MenuItem { text: "另存 JPEG"; enabled: root.opened; onTriggered: root.save(false) }
            MenuItem { text: "打开分层示例"; onTriggered: backend.sample() }
            MenuItem { action: Action { text: "关闭标签"; enabled: root.opened; shortcut: StandardKey.Close; onTriggered: root.closeTab(backend.index) } }
        }
        Menu {
            title: "编辑"
            MenuItem { action: undo }
            MenuItem { action: redo }
            MenuItem { action: Action { text: "全选"; shortcut: StandardKey.SelectAll; enabled: root.opened; onTriggered: backend.action("all") } }
            MenuItem { action: clear }
            MenuItem { action: fill }
        }
        Menu {
            title: "视图"
            MenuItem { action: fit }
            MenuItem { action: Action { text: "实际像素"; shortcut: "Ctrl+1"; onTriggered: surface.scaleTo(1) } }
            MenuItem { action: Action { text: "放大"; shortcut: StandardKey.ZoomIn; onTriggered: surface.scaleTo(surface.zoom*1.2) } }
            MenuItem { action: Action { text: "缩小"; shortcut: StandardKey.ZoomOut; onTriggered: surface.scaleTo(surface.zoom/1.2) } }
            MenuItem { text: "像素网格"; checkable: true; checked: surface.pixelGrid; onTriggered: surface.pixelGrid=checked }
        }
    }
    header: Strip {
        enabled: !backend.busy
        Command { text: "新建"; onClicked: fresh.trigger() }
        Command { text: "打开"; onClicked: openFile.trigger() }
        ToolSeparator {}
        Command { text: "撤销"; enabled: undo.enabled; onClicked: undo.trigger() }
        Command { text: "重做"; enabled: redo.enabled; onClicked: redo.trigger() }
        ToolSeparator {}
        Rectangle {
            implicitWidth: 32; implicitHeight: 26
            radius: 5; border.color: Theme.line
            color: backend.color
            MouseArea { anchors.fill: parent; onClicked: { tint.selectedColor=backend.color; tint.open() } }
        }
        Field {
            Layout.preferredWidth: 98
            maximumLength: 9
            Accessible.name: "前景色"
            text: String(backend.color)
            onEditingFinished: {
                if(/^#([0-9a-f]{6}|[0-9a-f]{8})$/i.test(text)) backend.color=text
                text=Qt.binding(()=>String(backend.color))
            }
        }
        Caption { visible: brushSize.visible; text: "半径" }
        SpinBox {
            id: brushSize
            visible: backend.tool==="brush" || backend.tool==="eraser"
            Layout.preferredWidth: 112
            from: 1; to: 1024; value: backend.radius*2; editable: true
            textFromValue: v=>String(v/2)
            valueFromText: s=>Math.round(Number(s)*2)
            validator: DoubleValidator { bottom: .5; top: 512; locale: "C" }
            onValueModified: backend.radius=value/2
        }
        Command { text: "填充"; enabled: fill.enabled; onClicked: fill.trigger() }
        Command { text: "取消选择"; enabled: clear.enabled; visible: !brushSize.visible; onClicked: clear.trigger() }
        Item { Layout.fillWidth: true }
        Command { text: "JPEG"; enabled: root.opened; onClicked: root.save(false) }
        Command { text: "另存 PNG"; primary: true; enabled: root.opened; onClicked: exportPng.trigger() }
    }
    RowLayout {
        anchors.fill: parent; spacing: 1
        Rectangle {
            color: Theme.panel
            Layout.preferredWidth: 78; Layout.fillHeight: true
            ColumnLayout {
                anchors.horizontalCenter: parent.horizontalCenter
                y: 14; spacing: 7
                Repeater {
                    model: ["抓手","吸管","矩形","椭圆","套索","画笔","橡皮","裁剪","文字"]
                    Command {
                        required property int index
                        required property string modelData
                        text: modelData
                        hint: modelData+"  "+"HIMOLBECT"[index]
                        checked: backend.tool===root.tools[index]
                        onClicked: { backend.tool=root.tools[index]; surface.forceActiveFocus() }
                    }
                }
            }
        }
        ColumnLayout {
            Layout.fillWidth: true; Layout.fillHeight: true; spacing: 1
            ListView {
                id: tabs
                model: backend.tabs
                Layout.fillWidth: true; Layout.preferredHeight: 40
                currentIndex: backend.index
                orientation: ListView.Horizontal
                spacing: 1
                clip: true
                delegate: Rectangle {
                    id: tab
                    required property int index
                    required property var modelData
                    width: Math.min(210, Math.max(150,label.implicitWidth+58)); height: tabs.height
                    color: backend.index===index ? Theme.raised : Theme.panel
                    Label {
                        id: label; textFormat: Text.PlainText
                        anchors { left: parent.left; leftMargin: 14; right: close.left; verticalCenter: parent.verticalCenter }
                        text: (tab.modelData.dirty ? "●  " : "")+tab.modelData.title
                        font.bold: backend.index===tab.index; elide: Text.ElideMiddle
                        MouseArea { anchors.fill: parent; onClicked: { backend.switchTo(tab.index); surface.forceActiveFocus() } }
                    }
                    Command {
                        id: close; anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter
                        text: "×"; hint: "关闭图像"; onClicked: root.closeTab(tab.index)
                    }
                    Rectangle { width: parent.width; height: 2; color: Theme.accent; visible: backend.index===tab.index; anchors.bottom: parent.bottom }
                }
            }
            Item {
                Layout.fillWidth: true; Layout.fillHeight: true; clip: true
                Surface {
                    id: surface
                    anchors.fill: parent
                    editor: backend
                    focus: true
                    Keys.onPressed: event => {
                        if(event.modifiers!==Qt.NoModifier || !event.text.length) return
                        const i="HIMOLBECT".indexOf(event.text.toUpperCase())
                        if(i<0) return
                        backend.tool=root.tools[i]
                        event.accepted=true
                    }
                }
                Row {
                    anchors.centerIn: parent
                    visible: !root.opened && !backend.busy
                    spacing: 12
                    Command { text: "新建图像"; onClicked: fresh.trigger() }
                    Command { text: "打开图片"; primary: true; onClicked: openFile.trigger() }
                }
                BusyIndicator { running: backend.busy; anchors.centerIn: parent }
            }
            Rectangle {
                Layout.fillWidth: true
                implicitHeight: 40
                color: Theme.panel
                RowLayout {
                    anchors { fill: parent; leftMargin: 8; rightMargin: 8 }
                    Command { text: "−"; onClicked: surface.scaleTo(surface.zoom/1.25) }
                    Field {
                        Layout.preferredWidth: 74
                        text: Math.round(surface.zoom*1000)/10+"%"
                        Accessible.name: "画布缩放百分比"
                        horizontalAlignment: Text.AlignHCenter
                        onEditingFinished: {
                            const n=Number(text.replace(/[%％]$/, ""))
                            if(n>0) surface.scaleTo(n/100)
                            text=Qt.binding(()=>Math.round(surface.zoom*1000)/10+"%")
                        }
                        onAccepted: surface.forceActiveFocus()
                    }
                    Command { text: "+"; onClicked: surface.scaleTo(surface.zoom*1.25) }
                    Command { text: "适合"; onClicked: fit.trigger() }
                    Command { text: "100%"; onClicked: surface.scaleTo(1) }
                    Item { Layout.fillWidth: true }
                    Caption {
                        Layout.maximumWidth: Math.max(80,tabs.width-310)
                        elide: Text.ElideRight
                        text: backend.tool==="crop" ? "拖动裁剪，松开应用，Esc 取消" : backend.tool==="text" ? "单击画布添加文字" : "空格拖动平移  ·  滚轮缩放"
                    }
                }
            }
        }
        LayerEditor {
            Layout.preferredWidth: 276
            Layout.fillHeight: true
            visible: root.opened
            enabled: !backend.busy
        }
    }
}
