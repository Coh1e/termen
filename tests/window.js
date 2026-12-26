import {title} from "./modules/主题.js";
const duplicate = await import("./modules/../modules/主题.js");
if (duplicate.title !== title || globalThis.loadCount !== 1) throw Error("duplicate module");
termole.set("main.title", title);
termole.set("mouse.hide-when-typing", true);
termole.set("main.resize-keep-grid", false);
termole.set("main.dpi-aware", true);
termole.set("main.font-bold", "monospace:pixelsize=18.5:weight=semibold");
termole.set("main.font-size-adjustment", "7.5%");
termole.set("main.font-size-adjustment", 0.75);
for (const step of [0, -1, "0px", "nan%", "%", "10em", false]) {
    try { termole.set("main.font-size-adjustment", step); }
    catch { continue; }
    throw Error("accepted invalid zoom step");
}
termole.set("main.initial-window-size-chars", "93x27");
termole.set("colors.background", "123456");
