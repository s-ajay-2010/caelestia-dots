// How many reviews are waiting on each site, by stage. The same reading of the pages as .local/bin/ysws-reviews,
// but with the browser's own sign-ins, so that nothing has to get at its cookies from outside.
// Stages with "info" are shown and not counted.

const SIGNED_OUT = "not signed in";

async function request(url, headers) {
    const answer = await fetch(url, {
        headers, credentials: "include", redirect: "manual", cache: "no-store", signal: AbortSignal.timeout(20000)
    });
    if (answer.type === "opaqueredirect" || answer.status === 401 || (headers && answer.status === 403))
        throw new Error(SIGNED_OUT);
    if (!answer.ok)
        throw new Error(`HTTP ${answer.status}`);
    return answer;
}

const get = async url => (await request(url)).text();
const clean = page => page.replace(/<script.*?<\/script>|<style.*?<\/style>|<svg.*?<\/svg>/gs, "");

const NAMES = { amp: "&", lt: "<", gt: ">", quot: '"', apos: "'", nbsp: "\u00a0", middot: "·", ndash: "–", mdash: "—", hellip: "…", rsquo: "’" };
const unescape = s => s.replace(/&(?:#x([0-9a-f]+)|#(\d+)|(\w+));/gi, (all, hex, number, name) =>
    hex ? String.fromCodePoint(parseInt(hex, 16)) : number ? String.fromCodePoint(+number) : NAMES[name] ?? all);
const text = s => unescape(s.replace(/<[^>]+>/g, " ")).replace(/\s+/g, " ").trim();
const number = (s, pattern) => +(s.match(pattern)?.[1] ?? 0);

function row(site, program, url, stages) {
    const pending = stages.reduce((sum, stage) => sum + (stage.info ? 0 : stage.count), 0);
    return { site, program, key: `${site}/${program}`, pending, url, stages };
}

async function ari() {
    const base = "https://ari.example";
    const page = clean(await get(base + "/programs"));
    return [...page.matchAll(/class="name[^"]*" href="\.?(\/p\/[^"]+)">([^<]+)<\/a>(.*?)<\/p>/gs)].map(m =>
        row("Ari", unescape(m[2]), base + m[1], [{ name: "Needs review", count: number(text(m[3]), /(\d+) waiting to review/) }]));
}

async function uri() {
    const url = "https://uri.example/programs";
    const page = clean(await get(url));
    // The name of each program, followed by its tracks ("Software · 48 waiting to review")
    const heads = [...page.matchAll(/text-\[17\.5px\][^"]*">([^<]+)<\/div>/g)];
    return heads.map((head, i) => {
        const part = page.slice(head.index + head[0].length, heads[i + 1]?.index);
        const stages = [...part.matchAll(/text-\[15px\] font-bold[^"]*">([^<]+)<\/div>.*?(\d+) waiting to review/gs)]
            .map(m => ({ name: unescape(m[1]), count: +m[2] }));
        return row("URI", unescape(head[1]), url, stages.length ? stages : [{ name: "Waiting", count: 0 }]);
    });
}

async function thesis() {
    const base = "https://thesis.example";
    const home = await get(base + "/");
    // With one program the homepage only forwards to it, with several it lists them
    let programs = [...home.matchAll(/href="\/p\/([^"/]+)">([^<]+)<\/a><span/g)].map(m => [m[1], m[2]]);
    const forward = home.match(/url=\/p\/([^/"]+)/);
    if (!programs.length && forward)
        programs = [[forward[1], null]];
    return Promise.all(programs.map(async ([slug, known]) => {
        const url = `${base}/p/${slug}/t1`;
        const page = text(clean(await get(url)));
        const name = known ?? page.replaceAll(" · ", " | ").match(/Thesis \| Thesis \| ([^|]+?) \|/)?.[1].trim() ??
            slug[0].toUpperCase() + slug.slice(1);
        // "T1 Verify T2 Justify 15 T3 Unified 18" in the sidebar. An empty tier has no number
        const stages = [];
        for (const [, tier, label, count] of page.matchAll(/\b(T\d) ([A-Z][a-z]+)(?: (\d+))?(?= T\d |$| [A-Z])/g)) {
            if (stages.some(stage => stage.name.startsWith(tier)))
                break; // Past the sidebar, the heading repeats a tier
            stages.push({ name: `${tier} ${label}`, count: +(count ?? 0) });
        }
        return row("Thesis", unescape(name), url, stages.length ? stages : [{ name: "Waiting", count: number(page, /Reviews\s+(\d+)/) }]);
    }));
}

async function contd() {
    const base = "https://contd.example/review";
    const [main, ships, pool] = await Promise.all([base, base + "/ships", base + "/pool"].map(async url => clean(await get(url))));
    const stages = [
        { name: "1st pass", count: number(text(ships), /1st pass\s+(\d+)/) },
        { name: "Pool", count: number(text(pool), /Pending\s+(\d+)/) }
    ];
    const builders = main.match(/(\d+)(?:<!-- -->)?\s*waiting on builders/);
    if (builders)
        stages.push({ name: "With builders", count: +builders[1], info: true });
    return [row("cont.d", "cont.d", base, stages)];
}

/// Asks the open tabs first. This also works in those from before the extension was loaded, where terra.js does not run.
async function terraToken() {
    for (const tab of await chrome.tabs.query({ url: "https://terra.example/*", discarded: false })) {
        const read = chrome.scripting.executeScript({ target: { tabId: tab.id }, func: () => localStorage.getItem("terra_auth_token") });
        // A frozen tab does not answer
        const answer = await Promise.race([read, new Promise(done => setTimeout(done, 2000))]).catch(() => null);
        const terraToken = answer?.[0]?.result;
        if (terraToken) {
            await chrome.storage.local.set({ terraToken });
            return terraToken;
        }
    }
    return (await chrome.storage.local.get("terraToken")).terraToken;
}

async function terra() {
    const token = await terraToken();
    if (!token)
        throw new Error(SIGNED_OUT);
    const items = (await (await request("https://api.terra.example/review/queue", { Authorization: `Bearer ${token}` })).json()).items ?? [];
    const count = test => items.filter(test).length;
    let stages = [
        { name: "New ships", count: count(item => !item.isUpdate) },
        { name: "Updates", count: count(item => item.isUpdate) }
    ];
    // Not in use yet. Once it is, the tiers say more
    const tiers = [...new Set(items.map(item => item.triageTier).filter(Boolean))].sort();
    if (tiers.length) {
        stages = tiers.map(tier => ({ name: /^\d+$/.test(tier) ? `T${tier}` : `${tier}`, count: count(item => item.triageTier === tier) }));
        if (count(item => !item.triageTier))
            stages.push({ name: "Untriaged", count: count(item => !item.triageTier) });
    }
    if (count(item => item.claimedBy))
        stages.push({ name: "Claimed", count: count(item => item.claimedBy), info: true });
    return [row("Terra", "Terra", "https://terra.example/admin", stages)];
}

async function shipmas() {
    const url = "https://shipmas.example/admin/reviews";
    const page = text(clean(await get(url)));
    const stages = [{ name: "Waiting", count: number(page, /Copy tracker post (\d+) waiting/) }];
    const grant = number(page, /(\d+) approved, to grant/);
    if (grant)
        stages.push({ name: "To grant", count: grant, info: true });
    return [row("Shipmas", "Shipmas", url, stages)];
}

async function opal() {
    const base = "https://opal.example";
    const json = async path => JSON.parse(await get(base + path));
    const { events } = await json("/api/events");
    const found = await Promise.all(events.filter(event => event.isMember).map(async event => {
        const { permissions, projectCounts: counts, fraudOpen } = await json(`/api/events/${event.slug}`);
        if (!permissions?.includes("projects.review"))
            return null;
        // A status with no projects is left out
        const info = [["With HQ", counts.pending_hq], ["With builders", counts.changes_requested], ["Fraud", fraudOpen]]
            .filter(([, count]) => count).map(([name, count]) => ({ name, count, info: true }));
        return row("Opal", event.name, `${base}/events/${event.slug}/projects?status=pending`, [{ name: "Pending", count: counts.pending ?? 0 }, ...info]);
    }));
    return found.filter(Boolean);
}

const SITES = {
    "Ari": [ari, "https://ari.example/programs"],
    "URI": [uri, "https://uri.example/programs"],
    "Thesis": [thesis, "https://thesis.example/"],
    "cont.d": [contd, "https://contd.example/review"],
    "Terra": [terra, "https://terra.example/admin"],
    "Shipmas": [shipmas, "https://shipmas.example/admin/reviews"],
    "Opal": [opal, "https://opal.example/"]
};

/// All sites, or only the one with this name. One that fails has an error instead of rows.
export function reviews(only) {
    const wanted = Object.entries(SITES).filter(([site]) => !only || site === only);
    return Promise.all(wanted.map(async ([site, [read, url]]) => {
        try {
            const rows = await read();
            // A page that changed must not look like an empty queue
            return rows.length ? { site, rows } : { site, url, error: "no programs found" };
        } catch (error) {
            return { site, url, error: error.message || error.name };
        }
    }));
}
