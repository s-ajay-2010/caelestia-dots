import { reviews } from "./sites.js";

// Brave starts caelestia.exe for this and passes on what the shell asks. An open connection keeps this script alive.
let port = null;

function connect() {
    if (port)
        return;
    port = chrome.runtime.connectNative("caelestia.dashboard");
    port.onMessage.addListener(receive);
    port.onDisconnect.addListener(() => {
        void chrome.runtime.lastError; // Read, or it is logged as an error
        port = null;
        chrome.alarms.create("connect", { delayInMinutes: 0.5 });
    });
}

async function receive(message) {
    if (message.type === "hello")
        return update(message.version);
    const reply = { id: message.id };
    try {
        if (message.type === "open")
            reply.title = await open(message.url);
        else if (message.type === "reviews")
            reply.sites = await reviews(message.site);
        else
            throw new Error("unknown request");
    } catch (error) {
        reply.error = error.message || error.name;
    }
    port?.postMessage(reply);
}

/// The files are newer than what runs here, so load them. Once each, in case this is not the folder they are in.
async function update(version) {
    const { tried } = await chrome.storage.local.get("tried");
    if (!version || version === chrome.runtime.getManifest().version || version === tried)
        return;
    await chrome.storage.local.set({ tried: version });
    chrome.runtime.reload();
}

/// Switches to a tab with this page, or one below it, and opens a new one if there is none. Returns the tab's title.
async function open(address) {
    const url = new URL(address);
    if (url.protocol !== "https:" && url.protocol !== "http:")
        throw new Error("not a web page");
    const path = url.pathname.replace(/\/$/, "");
    // Tabs of sites the extension has no access to have no url here
    const tabs = (await chrome.tabs.query({})).filter(tab => {
        const open = URL.parse(tab.url ?? "");
        return open?.origin === url.origin && (!url.search || open.search === url.search) &&
            (open.pathname === path || open.pathname.startsWith(path + "/"));
    });
    const exact = tab => new URL(tab.url).pathname.replace(/\/$/, "") === path;
    tabs.sort((a, b) => exact(b) - exact(a) || (b.lastAccessed ?? 0) - (a.lastAccessed ?? 0));

    let [tab] = tabs;
    if (tab) {
        await chrome.tabs.update(tab.id, { active: true });
    } else {
        const last = await chrome.windows.getLastFocused({ windowTypes: ["normal"] }).catch(() => null);
        if (!last || last.incognito) {
            await chrome.windows.create({ url: address, focused: true });
            return "";
        }
        tab = await chrome.tabs.create({ url: address, windowId: last.id });
    }
    const window = await chrome.windows.get(tab.windowId);
    await chrome.windows.update(tab.windowId, window.state === "minimized" ? { state: "normal", focused: true } : { focused: true });
    return tab.title ?? "";
}

chrome.runtime.onStartup.addListener(connect);
chrome.runtime.onInstalled.addListener(connect);
chrome.alarms.onAlarm.addListener(connect);
connect();
