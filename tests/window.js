import {title} from "./modules/主题.js";
const duplicate = await import("./modules/../modules/主题.js");
if (duplicate.title !== title || globalThis.loadCount !== 1) throw Error("duplicate module");
termen.set("main.title", title);
termen.set("mouse.hide-when-typing", true);
termen.set("main.resize-keep-grid", false);
termen.set("main.dpi-aware", true);
termen.set("main.font-bold", "monospace:pixelsize=18.5:weight=semibold");
termen.set("main.font-size-adjustment", "7.5%");
termen.set("main.font-size-adjustment", 0.75);
for (const step of [0, -1, "0px", "nan%", "%", "10em", false]) {
    try { termen.set("main.font-size-adjustment", step); }
    catch { continue; }
    throw Error("accepted invalid zoom step");
}
termen.set("main.initial-window-size-chars", "93x27");
termen.set("colors.background", "123456");
