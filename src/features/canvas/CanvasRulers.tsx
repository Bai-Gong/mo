import { selectActiveView, useDocsStore } from "../../core/document/store";

/** Coordinates share the canvas origin so ticks follow the image during pan and zoom. */
function Ruler({ vertical, length, origin, zoom }: {
  vertical?: boolean;
  length: number;
  origin: number;
  zoom: number;
}) {
  const base = 10 ** Math.floor(Math.log10(64 / zoom));
  const step = ([1, 2, 5, 10].find((n) => n * base * zoom >= 64) ?? 10) * base;
  const spacing = step * zoom;
  const first = Math.floor(-origin / spacing);
  const ticks = Array.from({ length: Math.ceil(length / spacing) + 2 }, (_, i) => {
    const index = first + i;
    const offset = origin + index * spacing;
    return <span key={index} style={vertical ? { top: offset, height: spacing } : { left: offset, width: spacing }}>{index * step}</span>;
  });
  return <div aria-hidden className={vertical ? "mo-ruler mo-ruler-y" : "mo-ruler mo-ruler-x"}>{ticks}</div>;
}

export function CanvasRulers() {
  const view = useDocsStore(selectActiveView);
  const size = useDocsStore((s) => s.viewportSize);
  if (!view || !size) return null;
  return (
    <>
      <Ruler length={size.width} origin={view.panX} zoom={view.zoom} />
      <Ruler vertical length={size.height} origin={view.panY} zoom={view.zoom} />
    </>
  );
}
