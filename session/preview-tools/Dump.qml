pragma Singleton
import QtQuick
import Quickshell
import Caelestia.Scheme

// Prints an item tree as text: position in the panel, size, radius, colour token, font.
Singleton {
    id: root
    readonly property var names: ["primary","onPrimary","primaryContainer","onPrimaryContainer","secondary","onSecondary","secondaryContainer","onSecondaryContainer","tertiary","onTertiary","tertiaryContainer","onTertiaryContainer","error","onError","errorContainer","onErrorContainer","success","onSuccess","successContainer","onSuccessContainer","surface","surfaceContainerLowest","surfaceContainerLow","surfaceContainer","surfaceContainerHigh","surfaceContainerHighest","onSurface","onSurfaceVariant","outline","outlineVariant","inverseSurface","inverseOnSurface","inversePrimary"]
    function hex(c: var): string { return [c.r, c.g, c.b].map(v => Math.round(v * 255).toString(16).padStart(2, "0")).join(""); }
    function col(c: var): string {
        if (c.a === 0) return "transparent";
        for (const pre of ["", "t."]) {
            const p = pre ? Colours.tPalette : Colours.palette;
            for (const n of names) if (Qt.colorEqual(p[n], c)) return pre + n;
        }
        for (const n of names) if (hex(Colours.palette[n]) === hex(c)) return `${n} ${Math.round(c.a * 100)}%`;
        return `#${hex(c)}` + (c.a < 1 ? ` ${Math.round(c.a * 100)}%` : "");
    }
    function brd(i: Item): bool { return i.radius !== undefined && (i.border?.width ?? 0) > 0 && i.border.color.a > 0 && !(i.border.width === 1 && Qt.colorEqual(i.border.color, "#000000")); }
    function r1(v: real): real { return Math.round(v * 10) / 10; }
    function type(i: var): string { return i.toString().replace(/_QML.*|\(.*/g, "").replace(/^QQuick/, "").replace(/^.*::/, ""); }
    function line(i: Item, o: Item, op: real): string {
        const p = i.mapToItem(o, 0, 0), t = type(i);
        let s = `${t} ${r1(p.x)},${r1(p.y)} ${r1(i.width)}×${r1(i.height)}`, own = false;
        if (i.scale !== 1) s += ` scale ${r1(i.scale * 10) / 10}`;
        if (i.rotation) s += ` rot ${r1(i.rotation)}`;
        if (i.text !== undefined && i.font !== undefined && i.contentWidth !== undefined) {
            if (!i.text) return "";
            const icon = i.font.family.includes("Material Symbols"), ax = i.font.variableAxes ?? {};
            s += ` "${String(i.text).replace(/<style[^]*?<\/style>|<title[^]*?<\/title>|<[^>]+>/g, "").trim().replace(/\n/g, "\\n").slice(0, 120)}" ${icon ? "icon" : i.font.family} ${i.fontInfo?.pixelSize ?? i.font.pixelSize}px w${i.font.weight} ${col(i.color)}`;
            s += ` ink ${r1(i.contentWidth)}×${r1(i.contentHeight)}`;
            for (const a of ["wdth", "FILL"]) if (ax[a] !== undefined && !(a === "FILL" && ax[a] == 0)) s += ` ${a} ${ax[a]}`;
            if (i.font.letterSpacing) s += ` spacing ${r1(i.font.letterSpacing)}`;
            if (i.width > i.contentWidth + 1 && i.horizontalAlignment === Text.AlignHCenter) s += " centred";
            if (i.width > i.contentWidth + 1 && i.horizontalAlignment === Text.AlignRight) s += " right";
            if (i.truncated) s += " elided";
            own = true;
        } else if (i.color !== undefined && i.color?.a !== undefined) {
            if (i.color.a > 0 || brd(i)) {
                own = true;
                if (i.radius !== undefined && !t.startsWith("Wavy")) {
                    const c = [i.topLeftRadius ?? i.radius, i.topRightRadius ?? i.radius, i.bottomRightRadius ?? i.radius, i.bottomLeftRadius ?? i.radius].map(v => r1(Math.min(v, i.width / 2, i.height / 2)));
                    s += c.every(v => v === c[0]) ? ` r${c[0]}` : ` r[${c.join(" ")}]`;
                }
                if (i.shape !== undefined) s += ` shape#${i.shape}`;
                s += " " + col(i.color);
                if (brd(i)) s += ` border ${i.border.width} ${col(i.border.color)}`;
            }
        } else if (i.source !== undefined && t !== "Loader" && !/ShaderEffect|Mask/.test(t)) own = true;
        if (op < .995) s += ` opacity ${Math.round(op * 100)}%`;
        return own ? s : "~" + s;
    }
    function walk(i: Item, o: Item, d: int, op: real, out: var): void {
        if (!i || type(i) === "StateLayer" || !i.visible || i.opacity < .01 || out.length > 1500) return;
        const no = op * i.opacity, l = line(i, o, i.opacity), n = out.length;
        const kids = Array.from(i.children).sort((a, b) => a.z - b.z); // paint order
        const comp = i.toString().includes("_QMLTYPE_") || i.toString().includes("_QML_");
        const own = l && l[0] !== "~", keep = own || (comp && l && i.width > 0 && i.height > 0 && kids.length > 0);
        if (keep) out.push("  ".repeat(d) + "- " + (own ? l : l.slice(1)));
        for (const k of kids) walk(k, o, keep ? d + 1 : d, no, out);
        if (keep && !own && out.length === n + 1) out.pop();
    }
    function dump(i: Item): string { const out = []; walk(i, i, 0, 1, out); return out.join("\n"); }
}
