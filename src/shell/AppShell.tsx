/** 图层与历史面板保持挂载，切换工作区时保留选择及原生历史状态。 */
import { useEffect, useState } from "react";
import { ThemeProvider } from "@baigong/fang";
import "@baigong/fang/tokens.css";
import { AppTitleBar, type Workspace } from "./AppTitleBar";
import { Toolbar } from "../features/canvas/Toolbar";
import { DocTabs } from "../features/canvas/DocTabs";
import { ToolOptionsBar } from "../features/canvas/ToolOptionsBar";
import { CanvasRulers } from "../features/canvas/CanvasRulers";
import { CanvasView } from "../features/canvas/CanvasView";
import { StatusBar } from "../features/statusbar/StatusBar";
import { LayersPanel } from "../features/layers/LayersPanel";
import { AdjustPanel } from "../features/adjust/AdjustPanel";
import { HistoryPanel } from "../features/history/HistoryPanel";
import { selectActiveDoc, useDocsStore } from "../core/document/store";

function EmptyState() {
  return (
    <div className="mo-empty">
      <p className="mo-empty__title">打开图像或新建文档</p>
      <p className="mo-empty__note">Ctrl+O 打开　·　Ctrl+N 新建</p>
    </div>
  );
}

/** 文本输入护栏：input/textarea/select 聚焦时拦下全局快捷键（捕获阶段优先于
 *  坊 useHotkeys 与 CanvasView 的 window 冒泡监听，输入不再被抢键）。 */
function useTextInputGuard() {
  useEffect(() => {
    const guard = (e: KeyboardEvent) => {
      const el = e.target as HTMLElement | null;
      // 缩放输入框自行处理回车和取消，并在目标处阻止冒泡。
      if (!el || el.classList.contains("mo-statusbar__zoom")) return;
      const tag = el.tagName;
      if (
        tag === "INPUT" ||
        tag === "TEXTAREA" ||
        tag === "SELECT" ||
        el.isContentEditable
      ) {
        e.stopImmediatePropagation();
      }
    };
    window.addEventListener("keydown", guard, true);
    return () => window.removeEventListener("keydown", guard, true);
  }, []);
}

export function AppShell() {
  const doc = useDocsStore(selectActiveDoc);
  const message = useDocsStore((s) => s.message);
  const [workspace, setWorkspace] = useState<Workspace>("compose");
  const [panel, setPanel] = useState<"layers" | "history">("layers");
  useTextInputGuard();

  return (
    <ThemeProvider theme="dark">
      <div className="app-shell">
        <AppTitleBar workspace={workspace} onWorkspace={setWorkspace} />
        <div className="app-main">
          <Toolbar />
          <main className="app-canvas-area">
            {doc && <ToolOptionsBar />}
            <DocTabs />
            {doc ? (
              <div className="mo-stage">
                <CanvasRulers />
                <CanvasView />
              </div>
            ) : <EmptyState />}
            <StatusBar />
          </main>
          <aside className="mo-inspector" aria-label="文档面板">
            <section className="mo-properties">
              <header>{workspace === "adjust" ? "调整属性" : "文档属性"}</header>
              {workspace === "adjust" ? <AdjustPanel /> : doc ? (
                <dl className="mo-doc-properties">
                  <dt>名称</dt><dd>{doc.name}</dd>
                  <dt>尺寸</dt><dd>{doc.width} × {doc.height} px</dd>
                  <dt>格式</dt><dd>{doc.format.toUpperCase()}</dd>
                  <dt>色彩配置</dt><dd>{doc.hasIcc ? "嵌入 ICC" : "无嵌入配置"}</dd>
                </dl>
              ) : <p className="mo-adjust__empty">当前没有打开的文档</p>}
            </section>
            <section className="mo-panel">
              <nav className="mo-panel-tabs" aria-label="面板">
                <button aria-pressed={panel === "layers"} onClick={() => setPanel("layers")}>图层</button>
                <button aria-pressed={panel === "history"} onClick={() => setPanel("history")}>历史</button>
              </nav>
              <div className="mo-panel-body" hidden={panel !== "layers"}><LayersPanel /></div>
              <div className="mo-panel-body" hidden={panel !== "history"}><HistoryPanel /></div>
            </section>
          </aside>
        </div>
        <div className="mo-feedback" role="status">
          <span className={message?.kind === "error" ? "mo-feedback-error" : ""}>{message?.text ?? (doc ? doc.name : "就绪")}</span>
        </div>
      </div>
    </ThemeProvider>
  );
}
